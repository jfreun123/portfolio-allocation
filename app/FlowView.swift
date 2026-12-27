import SwiftUI

struct FlowStop: Identifiable {
    let id: String
    let when: String
    let title: String
    var isEnd = false
    var isBad = false
}

struct WrappingRow: Layout {
    var spacing: CGFloat = 0
    var lineSpacing: CGFloat = 10

    private func lines(_ width: CGFloat, _ subviews: Subviews) -> [(indices: [Int], height: CGFloat)] {
        var lines: [(indices: [Int], height: CGFloat)] = []
        var used: CGFloat = 0
        for index in subviews.indices {
            let size = subviews[index].sizeThatFits(.unspecified)
            if lines.isEmpty || used + spacing + size.width > width {
                lines.append(([index], size.height))
                used = size.width
            } else {
                lines[lines.count - 1].indices.append(index)
                lines[lines.count - 1].height = max(lines[lines.count - 1].height, size.height)
                used += spacing + size.width
            }
        }
        return lines
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        let width = proposal.width ?? .infinity
        let lines = lines(width, subviews)
        let height = lines.reduce(0) { $0 + $1.height } + lineSpacing * CGFloat(max(lines.count - 1, 0))
        let widest = lines.map { line in
            line.indices.reduce(0) { $0 + subviews[$1].sizeThatFits(.unspecified).width }
                + spacing * CGFloat(line.indices.count - 1)
        }.max() ?? 0
        return CGSize(width: widest, height: height)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        var y = bounds.minY
        for line in lines(bounds.width, subviews) {
            var x = bounds.minX
            for index in line.indices {
                let size = subviews[index].sizeThatFits(.unspecified)
                subviews[index].place(
                    at: CGPoint(x: x, y: y + (line.height - size.height) / 2), proposal: ProposedViewSize(size))
                x += size.width + spacing
            }
            y += line.height + lineSpacing
        }
    }
}

struct FlowView: View {
    let stops: [FlowStop]
    let color: Color

    private func card(_ stop: FlowStop) -> some View {
        let tint = stop.isBad ? Palette.critical : color
        return VStack(alignment: .leading, spacing: 3) {
            Text(stop.when).font(.caption).foregroundStyle(stop.isEnd ? Color.white.opacity(0.85) : .secondary)
            Text(stop.title).fontWeight(.semibold).foregroundStyle(stop.isEnd ? Color.white : .primary)
        }
        .monospacedDigit()
        .lineLimit(1)
        .truncationMode(.tail)
        .frame(maxWidth: 220, alignment: .leading)
        .fixedSize()
        .padding(.horizontal, 14)
        .padding(.vertical, 9)
        .background(RoundedRectangle(cornerRadius: 9).fill(stop.isEnd ? tint : tint.opacity(0.12)))
        .overlay(RoundedRectangle(cornerRadius: 9).stroke(tint.opacity(stop.isEnd ? 0 : 0.45)))
    }

    var body: some View {
        WrappingRow {
            ForEach(stops) { stop in
                HStack(spacing: 0) {
                    card(stop)
                    if !stop.isEnd {
                        Image(systemName: "arrow.right")
                            .fontWeight(.semibold)
                            .foregroundStyle(.secondary)
                            .frame(width: 36)
                    }
                }
            }
        }
        .accessibilityElement(children: .combine)
    }
}
