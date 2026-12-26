import SwiftUI

struct EditCell: View {
    static let isRendering = CommandLine.arguments.contains("--render-screens")

    let text: String
    var prompt = ""
    var width: CGFloat = 100
    var alignment: TextAlignment = .trailing
    let save: (String) -> Void
    @State private var draft = ""
    @FocusState private var isFocused: Bool

    private func commit() {
        let entered = draft.trimmingCharacters(in: .whitespacesAndNewlines)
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
                .onSubmit { commit() }
                .onChange(of: isFocused) { if !isFocused { commit() } }
        }
    }
}
