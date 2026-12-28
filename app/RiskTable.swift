import SwiftUI

struct RiskTable: View {
    let risk: Risk
    @State private var showsWorkings = false

    private var market: String {
        risk.rows.dropFirst().first?.name ?? "the first fund"
    }

    private func percent(_ basisPoints: Int) -> String {
        String(format: "%.1f%%", Double(basisPoints) / 100)
    }

    private func ratio(_ hundredths: Int) -> String {
        String(format: "%.2f", Double(hundredths) / 100)
    }

    private func working(_ title: String, _ body: String) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).fontWeight(.semibold)
            Text(body).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
    }

    private var table: some View {
        Grid(alignment: .trailing, horizontalSpacing: 32, verticalSpacing: 7) {
            GridRow {
                Text("Risk, from \(risk.weeks) weekly returns").frame(maxWidth: .infinity, alignment: .leading).gridColumnAlignment(.leading)
                Text("Size of swings").frame(maxWidth: .infinity, alignment: .trailing).help("Volatility: how much weekly returns vary, scaled to a year. Lower is calmer")
                Text("Worst drop").frame(maxWidth: .infinity, alignment: .trailing).help("The deepest fall from an earlier high, by Friday values")
                Text("Sharpe").frame(maxWidth: .infinity, alignment: .trailing).help("Return above Treasury bills for each unit of swing. Higher is better")
                Text("Sortino").frame(maxWidth: .infinity, alignment: .trailing).help("Like Sharpe, but only weeks below Treasury bills count as risk. Higher is better")
                Text("Beta").frame(maxWidth: .infinity, alignment: .trailing).help("How far it tends to move when \(market) moves 1%")
            }
            .font(.caption)
            .foregroundStyle(.secondary)
            ForEach(risk.rows) { row in
                GridRow {
                    Text(row.symbol.isEmpty ? "Your portfolio" : "\(row.name) (\(row.symbol))")
                        .fontWeight(row.symbol.isEmpty ? .semibold : .regular)
                    Text(percent(row.volatility))
                    Text(percent(row.worstDrop))
                    Text(ratio(row.sharpe))
                    Text(row.hasSortino ? ratio(row.sortino) : "–")
                    Text(ratio(row.beta))
                }
            }
        }
        .monospacedDigit()
    }

    var body: some View {
        if risk.rows.isEmpty {
            Text(
                risk.weeks < risk.fewestWeeks
                    ? "Risk needs about six months of weekly values. Pick a longer period to see it."
                    : "Build or refresh the weekly history to compare risk."
            )
            .font(.caption)
            .foregroundStyle(.secondary)
        } else {
            VStack(alignment: .leading, spacing: 12) {
                table
                DisclosureGroup("How to read risk", isExpanded: $showsWorkings) {
                    VStack(alignment: .leading, spacing: 12) {
                        working(
                            "Size of swings",
                            "Volatility: the standard deviation of weekly returns, scaled to a year. In a typical "
                                + "year, returns land within about this much of their average two times out of three."
                        )
                        working(
                            "Worst drop",
                            "The deepest fall from an earlier high in this period, using Friday values. Your "
                                + "deposits are taken out, so adding money cannot hide a fall."
                        )
                        working(
                            "Sharpe",
                            "Average return above Treasury bills, divided by the size of the swings. It answers "
                                + "whether the extra risk was paid for. Treasury bills returned "
                                + "\(percent(risk.riskFree)) over this period."
                        )
                        working(
                            "Sortino",
                            "The same, but only weeks that did worse than Treasury bills count as risk, so big gains "
                                + "are not held against you."
                        )
                        working(
                            "Beta",
                            "How far each tends to move when \(market) moves 1%. Above 1 means larger moves in the "
                                + "same direction."
                        )
                        working(
                            "How far to trust it",
                            "A year or less of returns is too short for small differences in Sharpe or Sortino to "
                                + "mean much. Most of your weekly values are rebuilt from transactions and public "
                                + "prices, so your row is a close estimate."
                        )
                    }
                    .frame(maxWidth: 680, alignment: .leading)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(.top, 8)
                }
                .font(.callout)
            }
        }
    }
}
