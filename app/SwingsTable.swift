import SwiftUI

struct SwingsTable: View {
    let swings: Swings
    @State private var isOpen: Bool
    @State private var opened: Set<String>

    init(swings: Swings, startsOpen: Bool = false) {
        self.swings = swings
        _isOpen = State(initialValue: startsOpen)
        _opened = State(initialValue: startsOpen ? Set(swings.labels.prefix(1).map(\.label)) : [])
    }

    private func percent(_ basisPoints: Int) -> String {
        let tenths = (Double(basisPoints) / 10).rounded() / 10
        return String(format: "%.1f%%", tenths == 0 ? 0 : tenths)
    }

    private func forItsSize(_ share: SwingShare) -> String {
        share.money < 50 ? "" : String(format: "%.1f×", max(Double(share.swing) / Double(share.money), 0))
    }

    private var headline: String {
        let top = swings.holdings.prefix(3)
        let names = top.map(\.label)
        let list = names.count == 3 ? "\(names[0]), \(names[1]) and \(names[2])" : names.joined(separator: " and ")
        let swing = Double(top.reduce(0) { $0 + $1.swing }) / 100
        let money = Double(top.reduce(0) { $0 + $1.money }) / 100
        return String(format: "%@ caused %.0f%% of your swings with %.0f%% of your money.", list, swing, money)
    }

    private func cells(_ share: SwingShare) -> some View {
        Group {
            Text(percent(share.money)).foregroundStyle(.secondary)
            Text(percent(share.swing))
            Text(forItsSize(share)).foregroundStyle(share.swing > share.money ? Palette.critical : Color.secondary)
        }
    }

    private var table: some View {
        Grid(alignment: .trailing, horizontalSpacing: 32, verticalSpacing: 7) {
            GridRow {
                Text("Click a row for its holdings").gridColumnAlignment(.leading)
                Text("Share of your money").help("The average part of your money that was in it over the period")
                Text("Share of your swings").help("How much of the ups and downs of your whole portfolio it caused")
                Text("For its size").help("Share of swings divided by share of money. Above 1 adds more risk than its size")
            }
            .font(.caption)
            .foregroundStyle(.secondary)
            ForEach(swings.labels) { row in
                let isShown = opened.contains(row.label)
                GridRow {
                    HStack(spacing: 6) {
                        Image(systemName: "chevron.right")
                            .font(.caption2)
                            .foregroundStyle(.tertiary)
                            .rotationEffect(.degrees(isShown ? 90 : 0))
                        Text(row.label).lineLimit(1).fixedSize()
                    }
                    cells(row)
                }
                .contentShape(Rectangle())
                .onTapGesture { opened.formSymmetricDifference([row.label]) }
                .help("Click to show or hide the holdings in \(row.label)")
                if isShown {
                    ForEach(swings.holdings.filter { $0.category == row.label }) { holding in
                        GridRow {
                            Text(holding.label).padding(.leading, 20)
                            cells(holding)
                        }
                        .font(.callout)
                    }
                }
            }
        }
        .monospacedDigit()
    }

    var body: some View {
        if !swings.labels.isEmpty {
            VStack(alignment: .leading, spacing: 8) {
                Text(headline)
                DisclosureGroup("Where your swings come from", isExpanded: $isOpen) {
                    VStack(alignment: .leading, spacing: 14) {
                        table
                        Text(
                            "Each week's return is split into what every holding earned that week. A holding that moves a "
                                + "lot, and in step with the rest, gets a bigger share, and the shares add up to 100%. "
                                + "A negative share means it steadied the portfolio. This describes the period shown, "
                                + "with the amounts you held then, and is not a forecast."
                        )
                        .foregroundStyle(.secondary)
                        .frame(maxWidth: 680, alignment: .leading)
                        .fixedSize(horizontal: false, vertical: true)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(.top, 8)
                }
                .font(.callout)
            }
        }
    }
}
