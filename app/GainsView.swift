import SwiftUI

struct GainsView: View {
    let gains: Gains?
    @State private var sortPeriod = -1
    @State private var showsWorkings = false
    @State private var opened: Set<String> = []
    var startsOpen = false

    private func rate(_ row: GainRow, _ index: Int) -> String {
        guard index < row.hasRate.count, row.hasRate[index] else { return "" }
        return String(format: "%+.1f%%", Double(row.rate[index]) / 100)
    }

    private func sorted(_ rows: [GainRow], by period: Int) -> [GainRow] {
        rows.sorted { first, second in
            let a = period < first.hasRate.count && first.hasRate[period] ? first.rate[period] : Int.min
            let b = period < second.hasRate.count && second.hasRate[period] ? second.rate[period] : Int.min
            return a != b ? a > b : first.gain[period] > second.gain[period]
        }
    }

    private func cells(_ row: GainRow, _ gains: Gains) -> some View {
        ForEach(gains.periods.indices, id: \.self) { index in
            Text(Format.signedDollars(row.gain[index])).help(Format.signed(row.gain[index])).foregroundStyle(Palette.tone(row.gain[index]))
                .padding(.leading, 8)
            Text(rate(row, index)).foregroundStyle(Palette.tone(row.gain[index]))
                .frame(minWidth: 58, alignment: .trailing)
        }
    }

    private func holdings(in label: String, byAccount: Bool, _ gains: Gains, period: Int) -> [GainRow] {
        let found = gains.holdings.filter { (byAccount ? $0.account : $0.category) == label }
        let rows = found.map { holding in
            GainRow(
                label: byAccount ? holding.row.label : "\(holding.row.label) · \(holding.account)",
                value: holding.row.value, gain: holding.row.gain, hasRate: holding.row.hasRate, rate: holding.row.rate)
        }
        return rows.sorted { $0.gain[period] > $1.gain[period] }
    }

    private func table(_ title: String, _ rows: [GainRow], _ gains: Gains, period: Int, byAccount: Bool) -> some View {
        VStack(alignment: .leading, spacing: 10) {
            Text(title).font(.title2).fontWeight(.semibold)
            Grid(alignment: .trailing, horizontalSpacing: 14, verticalSpacing: 8) {
                GridRow {
                    Text("").gridColumnAlignment(.leading)
                    Text("Value now")
                    ForEach(gains.periods.indices, id: \.self) { index in
                        Text(gains.periods[index].name)
                            .fontWeight(index == period ? .semibold : .regular)
                            .foregroundStyle(index == period ? Color.primary : Color.secondary)
                            .gridCellColumns(2)
                    }
                }
                .font(.caption)
                .foregroundStyle(.secondary)
                ForEach(sorted(rows, by: period)) { row in
                    let key = "\(title)|\(row.label)"
                    let isOpen = opened.contains(key) || (startsOpen && row.id == sorted(rows, by: period).first?.id)
                    GridRow {
                        HStack(spacing: 6) {
                            Image(systemName: "chevron.right")
                                .font(.caption2)
                                .foregroundStyle(.tertiary)
                                .rotationEffect(.degrees(isOpen ? 90 : 0))
                            Text(row.label).lineLimit(1).fixedSize()
                        }
                        Text(Format.dollars(row.value)).foregroundStyle(.secondary)
                        cells(row, gains)
                    }
                    .contentShape(Rectangle())
                    .onTapGesture { opened.formSymmetricDifference([key]) }
                    .help("Click to show or hide the holdings in \(row.label)")
                    if isOpen {
                        ForEach(holdings(in: row.label, byAccount: byAccount, gains, period: period)) { holding in
                            GridRow {
                                Text(holding.label).lineLimit(1).fixedSize().padding(.leading, 20)
                                Text(holding.value == 0 ? "no longer held" : Format.dollars(holding.value))
                                    .foregroundStyle(.secondary)
                                cells(holding, gains)
                            }
                            .font(.callout)
                        }
                    }
                }
                Divider()
                GridRow {
                    Text(gains.total.label)
                    Text(Format.dollars(gains.total.value)).foregroundStyle(.secondary)
                    ForEach(gains.periods.indices, id: \.self) { index in
                        Text(Format.signedDollars(gains.total.gain[index])).help(Format.signed(gains.total.gain[index]))
                            .foregroundStyle(Palette.tone(gains.total.gain[index]))
                            .padding(.leading, 8)
                        Text(rate(gains.total, index)).foregroundStyle(Palette.tone(gains.total.gain[index]))
                    }
                }
                .fontWeight(.semibold)
            }
            .font(.title3)
            .monospacedDigit()
        }
    }

    private func working(_ title: String, _ body: String) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).fontWeight(.semibold)
            Text(body).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
    }

    var body: some View {
        if let gains, !gains.periods.isEmpty {
            let period = sortPeriod >= 0 && sortPeriod < gains.periods.count ? sortPeriod : gains.periods.count - 1
            VStack(alignment: .leading, spacing: 24) {
                HStack(spacing: 12) {
                    Text("Best first over").foregroundStyle(.secondary)
                    Picker("Sort by", selection: Binding(get: { period }, set: { sortPeriod = $0 })) {
                        ForEach(gains.periods.indices, id: \.self) { Text(gains.periods[$0].name).tag($0) }
                    }
                    .pickerStyle(.segmented)
                    .labelsHidden()
                    .fixedSize()
                    Text("click a row for its holdings ·").foregroundStyle(.secondary)
                    Text("ending \(Format.snapshotLabel(gains.to))").foregroundStyle(.secondary)
                }
                table("By account", gains.accounts, gains, period: period, byAccount: true)
                table("By label", gains.labels, gains, period: period, byAccount: false)
                DisclosureGroup("How these are worked out", isExpanded: $showsWorkings) {
                    VStack(alignment: .leading, spacing: 12) {
                        working(
                            "Gain",
                            "For each holding: its value at the end, less its value at the start, less the money "
                                + "that went into it. Buying and plan contributions count as money in; selling and "
                                + "dividends paid out as cash count as money out. So a gain is price moves plus "
                                + "dividends and interest, and never your own deposits."
                        )
                        working(
                            "Percent",
                            "The gain divided by the money that was in: the value at the start plus each amount "
                                + "put in, counted for the part of the period it was there. It is left blank when "
                                + "that is under $100."
                        )
                        working(
                            "Starting values",
                            "Your latest snapshot with every later transaction undone, at that day's prices. "
                                + gains.periods.map { "\($0.name) starts \(Format.snapshotLabel($0.from))" }
                                .joined(separator: "; ") + "."
                        )
                        working(
                            "Adding up",
                            "Interest on cash and fees paid in cash are the gain of an account's cash, under the "
                                + "cash label. Every row then adds up to the Everything row, which is the same "
                                + "dividends, interest and price moves shown on Put in vs earned."
                        )
                    }
                    .font(.callout)
                    .frame(maxWidth: 680, alignment: .leading)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(.top, 8)
                }
                .font(.callout)
            }
        } else {
            Text(
                "This view needs your transaction history. Choose another view and click "
                    + "\"Build or refresh weekly history\" once."
            )
            .foregroundStyle(.secondary)
        }
    }
}
