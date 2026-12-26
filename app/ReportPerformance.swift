import SwiftUI

struct ReportPerformance: View {
    let history: History
    let gains: Gains

    private let gray = Color(white: 0.4)

    private var shownPeriods: [Int] {
        gains.periods.indices.filter { gains.periods[$0].name != "6 months" }
    }

    private func rate(_ basisPoints: Int) -> String {
        String(format: "%+.1f%%", Double(basisPoints) / 100)
    }

    private func heading(_ text: String) -> some View {
        Text(text).font(.system(size: 10, weight: .semibold))
    }

    private func gainTable(_ title: String, _ rows: [GainRow]) -> some View {
        let last = gains.periods.count - 1
        return VStack(alignment: .leading, spacing: 5) {
            heading(title)
            Grid(alignment: .trailing, horizontalSpacing: 6, verticalSpacing: 4) {
                GridRow {
                    Text("").gridColumnAlignment(.leading)
                    ForEach(shownPeriods, id: \.self) {
                        Text(gains.periods[$0].name).gridCellColumns(2)
                    }
                }
                .foregroundStyle(gray)
                ForEach(rows.sorted { $0.gain[last] > $1.gain[last] } + [gains.total]) { row in
                    GridRow {
                        Text(row.label).lineLimit(1).fixedSize()
                        ForEach(shownPeriods, id: \.self) { index in
                            Text(Format.signedDollars(row.gain[index])).fixedSize()
                            Text(row.hasRate[index] ? rate(row.rate[index]) : "").fixedSize()
                                .frame(width: 36, alignment: .trailing)
                        }
                    }
                    .fontWeight(row.id == gains.total.id ? .semibold : .regular)
                }
            }
        }
    }

    var body: some View {
        let start = history.total.first ?? 0
        let end = history.total.last ?? 0
        let putIn = history.contributed.reduce(0, +)
        let income = history.income.reduce(0, +)
        VStack(alignment: .leading, spacing: 20) {
            Text("How it has done since \(history.dates.first ?? "")").font(.system(size: 12, weight: .semibold))
            HStack(alignment: .top, spacing: 0) {
                ReportStat(title: "Started with", value: Format.money(start))
                ReportStat(title: "Money put in", value: Format.signed(putIn))
                ReportStat(title: "Dividends and interest", value: Format.signed(income))
                ReportStat(title: "Price moves", value: Format.signed(end - start - putIn - income))
                ReportStat(title: "Now", value: Format.money(end))
            }
            VStack(alignment: .leading, spacing: 5) {
                heading("Compared with index funds, had the same money gone in on the same days")
                Grid(alignment: .trailing, horizontalSpacing: 20, verticalSpacing: 4) {
                    GridRow {
                        Text("").gridColumnAlignment(.leading)
                        Text("How the investments did")
                        Text("What the dollars earned")
                        Text("Worth now")
                    }
                    .foregroundStyle(gray)
                    GridRow {
                        Text("This portfolio")
                        Text(rate(history.cumulativeReturn.last ?? 0))
                        Text(rate(history.dollarReturn))
                        Text(Format.money(end))
                    }
                    .fontWeight(.semibold)
                    ForEach(history.benchmarks) { fund in
                        GridRow {
                            Text("\(fund.name) (\(fund.symbol))")
                            Text(rate(fund.fundReturn))
                            Text(rate(fund.dollarReturn))
                            Text(Format.money(fund.values.last ?? 0))
                        }
                    }
                }
            }
            gainTable("Gains by account", gains.accounts)
            gainTable("Gains by label", gains.labels)
            Text(
                "Gains are price moves plus dividends and interest, never deposits. Percentages divide a gain by the "
                    + "money that was in, counting each amount for the part of the period it was there. How the "
                    + "investments did ignores the timing of deposits; what the dollars earned counts it. Values "
                    + "before the first snapshot are rebuilt from transactions and public prices."
            )
            .font(.system(size: 8))
            .foregroundStyle(gray)
            .fixedSize(horizontal: false, vertical: true)
        }
        .font(.system(size: 8.5))
        .monospacedDigit()
    }
}
