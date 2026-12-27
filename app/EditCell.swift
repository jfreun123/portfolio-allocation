import SwiftUI

private struct HighlightsTyped: EnvironmentKey {
    static let defaultValue = false
}

extension EnvironmentValues {
    var highlightsTyped: Bool {
        get { self[HighlightsTyped.self] }
        set { self[HighlightsTyped.self] = newValue }
    }
}

struct EditCell: View {
    static let isRendering = CommandLine.arguments.contains("--render-screens")

    let text: String
    var prompt = ""
    var width: CGFloat = 100
    var alignment: TextAlignment = .trailing
    var isWholeNumber = false
    var isMoney = false
    var fontSize: CGFloat = 13
    let save: (String) -> Void
    @State private var isFocused = false
    @Environment(\.highlightsTyped) private var highlightsTyped

    private var isMarked: Bool { highlightsTyped && !text.isEmpty && !prompt.isEmpty }

    private var box: some View {
        RoundedRectangle(cornerRadius: 5)
            .fill(isMarked ? Color.accentColor.opacity(0.16) : .clear)
            .overlay(
                RoundedRectangle(cornerRadius: 5)
                    .strokeBorder(isFocused ? Color.accentColor : isMarked ? Color.accentColor.opacity(0.5) : Color.secondary.opacity(0.25)))
            .animation(.easeOut(duration: 0.15), value: isMarked)
    }

    var body: some View {
        if EditCell.isRendering {
            Text(text.isEmpty ? prompt : text)
                .foregroundStyle(text.isEmpty ? .secondary : .primary)
                .lineLimit(1)
                .padding(.vertical, 3)
                .padding(.horizontal, 6)
                .frame(width: width, alignment: alignment == .trailing ? .trailing : .leading)
                .background(box)
        } else {
            FixedField(
                text: text, prompt: prompt, alignment: alignment == .trailing ? .right : .left,
                isWholeNumber: isWholeNumber, isMoney: isMoney || (text + prompt).contains("$"), fontSize: fontSize, isFocused: $isFocused, save: save
            )
            .frame(width: width - 8, height: fontSize + 4)
            .padding(.vertical, 3)
            .padding(.horizontal, 4)
            .background(box)
        }
    }
}

private final class QuietField: NSTextField {
    var focused: () -> Void = {}
    var selectsAll = false

    override var intrinsicContentSize: NSSize {
        NSSize(width: NSView.noIntrinsicMetric, height: NSView.noIntrinsicMetric)
    }

    override func invalidateIntrinsicContentSize() {}

    override func mouseDown(with event: NSEvent) {
        let wasEditing = currentEditor() != nil
        super.mouseDown(with: event)
        if selectsAll, !wasEditing, let editor = currentEditor(), editor.selectedRange.length == 0 {
            editor.selectAll(nil)
        }
    }

    override func becomeFirstResponder() -> Bool {
        let accepted = super.becomeFirstResponder()
        if accepted { focused() }
        return accepted
    }
}

private struct FixedField: NSViewRepresentable {
    let text: String
    let prompt: String
    let alignment: NSTextAlignment
    let isWholeNumber: Bool
    let isMoney: Bool
    let fontSize: CGFloat
    @Binding var isFocused: Bool
    let save: (String) -> Void

    @MainActor final class Coordinator: NSObject, NSTextFieldDelegate {
        var owner: FixedField
        var shown: String?

        init(_ owner: FixedField) { self.owner = owner }

        func controlTextDidChange(_ notification: Notification) {
            guard let field = notification.object as? NSTextField else { return }
            if owner.isMoney, let editor = field.currentEditor() {
                let edited = MoneyText.edit(field.stringValue, caret: editor.selectedRange.location)
                if edited.text != field.stringValue {
                    field.stringValue = edited.text
                    editor.selectedRange = NSRange(location: edited.caret, length: 0)
                }
            }
            guard owner.isWholeNumber else { return }
            let digits = Self.digits(field.stringValue)
            if digits != field.stringValue { field.stringValue = digits }
        }

        func controlTextDidEndEditing(_ notification: Notification) {
            guard let field = notification.object as? NSTextField else { return }
            let entered = owner.isWholeNumber
                ? Self.digits(field.stringValue) : field.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
            let before = owner.text
            field.stringValue = before
            let owner = owner
            DispatchQueue.main.async {
                owner.isFocused = field.currentEditor() != nil
                if entered != before { owner.save(entered) }
            }
        }

        func control(_ control: NSControl, textView: NSTextView, doCommandBy command: Selector) -> Bool {
            if owner.isMoney, textView.selectedRange().length == 0 {
                let place = textView.selectedRange().location
                let text = textView.string as NSString
                if command == #selector(NSResponder.deleteBackward(_:)), place > 0, text.substring(with: NSRange(location: place - 1, length: 1)) == "," {
                    textView.setSelectedRange(NSRange(location: place - 1, length: 0))
                }
                if command == #selector(NSResponder.deleteForward(_:)), place < text.length, text.substring(with: NSRange(location: place, length: 1)) == "," {
                    textView.setSelectedRange(NSRange(location: place + 1, length: 0))
                }
            }
            guard command == #selector(NSResponder.cancelOperation(_:)) else { return false }
            (control as? NSTextField)?.stringValue = owner.text
            control.window?.makeFirstResponder(nil)
            return true
        }

        static func digits(_ entered: String) -> String {
            String(entered.filter { ("0"..."9").contains($0) }.prefix(3))
        }
    }

    func makeCoordinator() -> Coordinator { Coordinator(self) }

    func makeNSView(context: Context) -> QuietField {
        let field = QuietField()
        field.isBordered = false
        field.drawsBackground = false
        field.focusRingType = .none
        field.usesSingleLineMode = true
        field.cell?.isScrollable = true
        field.cell?.wraps = false
        field.alignment = alignment
        field.font = .monospacedDigitSystemFont(ofSize: fontSize, weight: .regular)
        field.delegate = context.coordinator
        return field
    }

    func updateNSView(_ field: QuietField, context: Context) {
        context.coordinator.owner = self
        field.focused = { DispatchQueue.main.async { isFocused = true } }
        field.selectsAll = alignment == .right
        field.isEnabled = context.environment.isEnabled
        if context.coordinator.shown != text || field.currentEditor() == nil, field.stringValue != text {
            field.stringValue = text
        }
        context.coordinator.shown = text
        if field.placeholderAttributedString?.string != prompt {
            let style = NSMutableParagraphStyle()
            style.alignment = alignment
            field.placeholderAttributedString = NSAttributedString(
                string: prompt,
                attributes: [
                    .foregroundColor: NSColor.secondaryLabelColor, .paragraphStyle: style,
                    .font: NSFont.monospacedDigitSystemFont(ofSize: fontSize, weight: .regular),
                ])
        }
    }

    func sizeThatFits(_ proposal: ProposedViewSize, nsView: QuietField, context: Context) -> CGSize? {
        CGSize(width: proposal.width ?? 80, height: proposal.height ?? fontSize + 4)
    }
}
