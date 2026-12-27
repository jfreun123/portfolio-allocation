import SwiftUI

struct InfoLabel: View {
    let title: String
    let detail: String
    @State private var isShown = false

    var body: some View {
        HStack(spacing: 5) {
            Text(title).lineLimit(1)
            Image(systemName: "info.circle")
                .font(.caption)
                .foregroundStyle(isShown ? .primary : .tertiary)
        }
        .contentShape(Rectangle())
        .onHover { isShown = $0 }
        .popover(isPresented: $isShown, arrowEdge: .leading) {
            VStack(alignment: .leading, spacing: 6) {
                Text(title).font(.headline)
                Text(detail).fixedSize(horizontal: false, vertical: true)
            }
            .frame(width: 280, alignment: .leading)
            .padding(12)
        }
        .accessibilityHint(detail)
    }
}
