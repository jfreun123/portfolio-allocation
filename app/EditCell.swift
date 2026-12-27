import SwiftUI

struct EditCell: View {
    static let isRendering = CommandLine.arguments.contains("--render-screens")

    let text: String
    var prompt = ""
    var width: CGFloat = 100
    var alignment: TextAlignment = .trailing
    var isWholeNumber = false
    let save: (String) -> Void
    @State private var draft = ""
    @FocusState private var isFocused: Bool

    private func digits(_ entered: String) -> String {
        String(entered.filter { ("0"..."9").contains($0) }.prefix(3))
    }

    private func commit() {
        let entered = isWholeNumber ? digits(draft) : draft.trimmingCharacters(in: .whitespacesAndNewlines)
        if entered != text {
            save(entered)
        }
        draft = text
    }

    var body: some View {
        if EditCell.isRendering {
            Text(text.isEmpty ? prompt : text)
                .foregroundStyle(text.isEmpty ? .secondary : .primary)
                .lineLimit(1)
                .padding(.vertical, 3)
                .padding(.horizontal, 6)
                .frame(width: width, alignment: alignment == .trailing ? .trailing : .leading)
                .background(RoundedRectangle(cornerRadius: 5).stroke(Color.secondary.opacity(0.25)))
        } else {
            TextField("", text: $draft, prompt: Text(prompt).foregroundStyle(.secondary))
                .textFieldStyle(.plain)
                .multilineTextAlignment(alignment)
                .focused($isFocused)
                .padding(.vertical, 3)
                .padding(.horizontal, 6)
                .frame(width: width)
                .background(
                    RoundedRectangle(cornerRadius: 5)
                        .stroke(isFocused ? Color.accentColor : Color.secondary.opacity(0.25)))
                .onAppear { draft = text }
                .onChange(of: text) { draft = text }
                .onChange(of: draft) {
                    if isWholeNumber, digits(draft) != draft {
                        DispatchQueue.main.async { draft = digits(draft) }
                    }
                }
                .onSubmit { commit() }
                .onChange(of: isFocused) { if !isFocused { commit() } }
        }
    }
}
