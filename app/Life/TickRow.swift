import SwiftUI

struct BetMark: View {
    let kind: BetKind

    var body: some View {
        Text("BET")
            .font(.caption2)
            .fontWeight(.bold)
            .foregroundStyle(.primary)
            .padding(.horizontal, 6)
            .padding(.vertical, 2)
            .background(Capsule().fill(kind.color.opacity(0.35)))
            .fixedSize()
            .help("A bet: mostly out of your control. “What could change it” shows what happens if it goes worse or better")
    }
}

struct TickRow<Label: View>: View {
    let isTicked: Bool
    let color: Color
    let effect: String
    let effectColor: Color
    var whyMoot: String?
    let toggle: () -> Void
    @ViewBuilder let label: Label

    private func tick() {
        NSApp?.keyWindow?.makeFirstResponder(nil)
        if whyMoot == nil || isTicked { toggle() }
    }

    var body: some View {
        HStack(spacing: 8) {
            Button(action: tick) {
                Image(systemName: isTicked ? "checkmark.square.fill" : "square")
                    .font(.title3)
                    .foregroundStyle(isTicked && whyMoot == nil ? color : .secondary)
                    .opacity(whyMoot == nil ? 1 : 0.5)
            }
            .buttonStyle(.plain)
            .accessibilityAddTraits(isTicked ? .isSelected : [])
            HStack(spacing: 6) { label }.opacity(whyMoot == nil ? 1 : 0.4)
            Spacer(minLength: 8)
            Text(whyMoot ?? effect).foregroundStyle(whyMoot == nil ? effectColor : .secondary)
        }
        .lineLimit(1)
        .frame(height: 32)
        .padding(.horizontal, 8)
        .background(RoundedRectangle(cornerRadius: 6).fill(!isTicked ? .clear : whyMoot == nil ? color.opacity(0.14) : Color.secondary.opacity(0.08)))
        .contentShape(Rectangle())
        .onTapGesture(perform: tick)
    }
}

struct TickHeading: View {
    let title: String
    let trailing: String

    var body: some View {
        HStack {
            Text(title).font(.headline)
            Spacer()
            Text(trailing).font(.callout).foregroundStyle(.secondary)
        }
        .padding(.horizontal, 8)
        .padding(.bottom, 4)
    }
}
