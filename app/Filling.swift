import SwiftUI

private struct IsRoomyKey: EnvironmentKey { static let defaultValue = false }

extension EnvironmentValues {
    var isRoomy: Bool {
        get { self[IsRoomyKey.self] }
        set { self[IsRoomyKey.self] = newValue }
    }
}

struct SideBySideLayout: Layout {
    let minWidth: CGFloat
    let spacing: CGFloat
    let stacked: CGFloat

    private func frames(in width: CGFloat, _ views: Subviews) -> [CGRect] {
        let isSplit = width >= minWidth * 2 + spacing
        let column = isSplit ? (width - spacing) / 2 : width
        var next = CGPoint.zero
        return views.map { view in
            let height = view.sizeThatFits(ProposedViewSize(width: column, height: nil)).height
            let frame = CGRect(origin: next, size: CGSize(width: column, height: height))
            if isSplit { next.x += column + spacing } else { next.y += height + stacked }
            return frame
        }
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let width = proposal.replacingUnspecifiedDimensions(by: CGSize(width: minWidth, height: 0)).width
        return CGSize(width: width, height: frames(in: width, subviews).map(\.maxY).max() ?? 0)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        for (view, frame) in zip(subviews, frames(in: bounds.width, subviews)) {
            view.place(at: CGPoint(x: bounds.minX + frame.minX, y: bounds.minY + frame.minY), proposal: ProposedViewSize(frame.size))
        }
    }
}

struct SideBySide<Leading: View, Trailing: View>: View {
    var minWidth: CGFloat = 540
    var spacing: CGFloat = 48
    var stacked: CGFloat = 24
    @ViewBuilder let leading: Leading
    @ViewBuilder let trailing: Trailing

    var body: some View {
        SideBySideLayout(minWidth: minWidth, spacing: spacing, stacked: stacked) {
            VStack(alignment: .leading, spacing: 0) { leading }.frame(maxWidth: .infinity, alignment: .topLeading)
            VStack(alignment: .leading, spacing: 0) { trailing }.frame(maxWidth: .infinity, alignment: .topLeading)
        }
    }
}

struct TwoColumns<Item: Identifiable, Row: View>: View {
    let items: [Item]
    var minWidth: CGFloat = 540
    var spacing: CGFloat = 48
    var rowSpacing: CGFloat = 14
    var leads = true
    @ViewBuilder let row: (Item) -> Row

    private func column(_ items: ArraySlice<Item>) -> some View {
        VStack(alignment: .leading, spacing: rowSpacing) { ForEach(items) { row($0) } }
    }

    var body: some View {
        let half = (items.count + (leads ? 1 : 0)) / 2
        SideBySide(minWidth: minWidth, spacing: spacing, stacked: rowSpacing) {
            column(items.prefix(half))
        } trailing: {
            column(items.dropFirst(half))
        }
    }
}

struct AmountBar: View {
    let amount: Int
    let largest: Int
    var color: Color?

    var body: some View {
        GeometryReader { space in
            let share = CGFloat(abs(amount)) / CGFloat(max(largest, 1))
            RoundedRectangle(cornerRadius: 3)
                .fill(color ?? (amount < 0 ? Palette.critical : Palette.good))
                .frame(width: amount == 0 ? 0 : max(space.size.width * share, 2), height: 12)
                .frame(maxHeight: .infinity, alignment: .center)
        }
        .frame(minWidth: 80, maxWidth: .infinity)
        .frame(height: 12)
        .accessibilityHidden(true)
    }
}
