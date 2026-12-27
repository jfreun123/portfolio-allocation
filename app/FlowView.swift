import SwiftUI

struct FlowStop: Identifiable {
    let id: String
    let when: String
    let title: String
    var age: String?
    var ageDefault = "now"
    var ageSuffix = ""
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
    let selected: String?
    let select: (String) -> Void
    let setAge: (String, String) -> Void

    @ViewBuilder
    private func step(_ stop: FlowStop) -> some View {
        if stop.id == selected {
            card(stop)
        } else {
            Button { select(stop.id) } label: { card(stop) }
                .buttonStyle(.plain)
                .help(stop.isEnd ? "Click to change how far ahead to look" : "Click to see and change this")
        }
    }

    private func name(_ stop: FlowStop) -> some View {
        Text(stop.title).fontWeight(.semibold).foregroundStyle(stop.isEnd ? Color.white : .primary)
    }

    private func card(_ stop: FlowStop) -> some View {
        let isSelected = stop.id == selected
        let tint = stop.isBad ? Palette.critical : color
        return VStack(alignment: .leading, spacing: 3) {
            ZStack(alignment: .leading) {
                if stop.age != nil {
                    HStack(spacing: 5) {
                        Text("At")
                        Color.clear.frame(width: 44, height: 22)
                        Text(stop.ageSuffix)
                    }
                    .font(.callout)
                    .hidden()
                }
                if isSelected, let age = stop.age {
                    HStack(spacing: 5) {
                        Text("At")
                        EditCell(text: age, prompt: stop.ageDefault, width: 44, isWholeNumber: true, fontSize: 12) { setAge(stop.id, $0) }
                            .foregroundStyle(.primary)
                            .background(RoundedRectangle(cornerRadius: 5).fill(.background))
                        Text(stop.ageSuffix)
                    }
                    .font(.callout)
                    .foregroundStyle(stop.isEnd ? Color.white : .secondary)
                } else {
                    Text(stop.when).font(.callout).foregroundStyle(stop.isEnd ? Color.white.opacity(0.85) : .secondary)
                }
            }
            .frame(height: 24)
            name(stop)
        }
        .monospacedDigit()
        .lineLimit(1)
        .truncationMode(.tail)
        .frame(maxWidth: 220, alignment: .leading)
        .fixedSize()
        .padding(.horizontal, 14)
        .frame(height: 62)
        .background(
            RoundedRectangle(cornerRadius: 9).fill(stop.isEnd ? tint : tint.opacity(isSelected ? 0.3 : 0.12)))
        .overlay(
            RoundedRectangle(cornerRadius: 9)
                .strokeBorder(
                    isSelected ? (stop.isEnd ? Color.primary : tint) : tint.opacity(stop.isEnd ? 0 : 0.45),
                    lineWidth: isSelected ? 2.5 : 1))
        .contentShape(RoundedRectangle(cornerRadius: 9))
        .accessibilityAddTraits(isSelected ? .isSelected : [])
    }

    var body: some View {
        WrappingRow {
            ForEach(stops) { stop in
                HStack(spacing: 0) {
                    step(stop)
                    if !stop.isEnd {
                        Image(systemName: "arrow.right")
                            .fontWeight(.semibold)
                            .foregroundStyle(.secondary)
                            .frame(width: 36)
                    }
                }
            }
        }
    }
}
