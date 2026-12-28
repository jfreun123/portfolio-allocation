import SwiftUI

struct FlowsSummary: View {
    let history: History
    let start: Int
    let putIn: Int
    let income: Int
    let end: Int
    let isWholePortfolio: Bool
    @State private var showsWorkings = false

    private var moved: Int { end - start - putIn - income }

    private var timeWeighted: Int {
        history.cumulativeReturn.last ?? 0
    }

    private func rate(_ basisPoints: Int) -> String {
        String(format: "%+.2f%%", Double(basisPoints) / 100)
    }

    private func tile(_ title: String, _ value: String, tone: Int? = nil) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title).font(.caption).foregroundStyle(.secondary)
            Text(value).font(.title3).monospacedDigit()
                .foregroundStyle(tone.map { Palette.tone($0) } ?? Color.primary)
        }
    }

    private func sign(_ symbol: String) -> some View {
        Text(symbol).font(.title3).foregroundStyle(.tertiary).frame(maxWidth: .infinity).padding(.top, 18)
    }

    private func gap(_ fund: BenchmarkLine) -> String {
        let difference = end - (fund.values.last ?? end)
        if difference == 0 { return "level with it" }
        return "you are \(Format.money(abs(difference))) \(difference > 0 ? "ahead" : "behind")"
    }

    private func working(_ title: String, _ body: String) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).fontWeight(.semibold)
            Text(body).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            HStack(alignment: .top, spacing: 0) {
                tile("Started with", Format.money(start))
                sign("+")
                tile("Money you put in", Format.money(putIn))
                sign("+")
                tile("Dividends and interest", Format.money(income), tone: income)
                sign("+")
                tile("Price moves", Format.money(moved), tone: moved)
                sign("=")
                tile("Now", Format.money(end))
            }

            if isWholePortfolio {
                Grid(alignment: .trailing, horizontalSpacing: 32, verticalSpacing: 7) {
                    GridRow {
                        Text("Over the same dates").frame(maxWidth: .infinity, alignment: .leading).gridColumnAlignment(.leading)
                        Text("How the investments did").frame(maxWidth: .infinity, alignment: .trailing)
                        Text("What your dollars earned").frame(maxWidth: .infinity, alignment: .trailing)
                        Text("Worth now").frame(maxWidth: .infinity, alignment: .trailing)
                        Text("").frame(maxWidth: .infinity, alignment: .leading).gridColumnAlignment(.leading)
                    }
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    GridRow {
                        Text("Your portfolio").fontWeight(.semibold)
                        Text(rate(timeWeighted)).foregroundStyle(Palette.tone(timeWeighted))
                        Text(rate(history.dollarReturn)).foregroundStyle(Palette.tone(history.dollarReturn))
                        Text(Format.money(end))
                        Text("")
                    }
                    ForEach(history.benchmarks) { fund in
                        GridRow {
                            Text("\(fund.name) (\(fund.symbol))")
                            Text(rate(fund.fundReturn)).foregroundStyle(Palette.tone(fund.fundReturn))
                            Text(rate(fund.dollarReturn)).foregroundStyle(Palette.tone(fund.dollarReturn))
                            Text(Format.money(fund.values.last ?? 0))
                            Text(gap(fund)).foregroundStyle(.secondary)
                        }
                    }
                }
                .monospacedDigit()
                if history.benchmarks.isEmpty {
                    Text("Build or refresh the weekly history to compare with index funds.")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
            }

            if history.exactFlows {
                DisclosureGroup("How these are worked out", isExpanded: $showsWorkings) {
                    VStack(alignment: .leading, spacing: 12) {
                        working(
                            "Started with",
                            (history.estimated.first ?? false)
                                ? "What you held on \(Format.snapshotLabel(history.dates.first ?? "")): your latest "
                                    + "snapshot with every later transaction undone, at that day's prices."
                                : "Your snapshot of \(Format.snapshotLabel(history.dates.first ?? ""))."
                        )
                        working(
                            "Money you put in",
                            "Every deposit, withdrawal and transfer in your transaction history since then, added "
                                + "up. A move between two of your own accounts cancels out."
                        )
                        working(
                            "Dividends and interest",
                            "Every dividend, interest payment and capital-gain distribution in your transaction "
                                + "history since then, reinvested or not."
                        )
                        working(
                            "Price moves",
                            "Not looked up. It is the change in value left over once money put in and dividends "
                                + "and interest are taken out, so it includes fees."
                        )
                        if isWholePortfolio {
                            working(
                                "How the investments did",
                                "The return of each of the \(max(history.dates.count - 1, 0)) periods on the chart, "
                                    + "compounded. A period's return is its dividends, interest and price moves "
                                    + "divided by its starting value plus half of what you put in during it. Every "
                                    + "period counts the same however much money was in."
                            )
                            working(
                                "What your dollars earned",
                                "\(Format.money(income + moved)) of dividends, interest and price moves divided by "
                                    + "\(Format.money(history.averageInvested)), your average money invested: what "
                                    + "you started with, plus each deposit counted for the part of the time it "
                                    + "was in."
                            )
                            working(
                                "Why those two differ",
                                "A gain or loss moves more dollars when more money is in. The second figure counts "
                                    + "that and the first does not."
                            )
                            if !history.benchmarks.isEmpty {
                                working(
                                    "Index funds",
                                    "Each fund's daily price from Yahoo, adjusted so dividends count as reinvested. "
                                        + "How it did is the change in that price over the same dates. For the "
                                        + "other columns your starting value and every deposit are put into the "
                                        + "fund on the same days you made them, and what your dollars earned "
                                        + "divides by the same average money invested."
                                )
                            }
                        }
                    }
                    .font(.callout)
                    .frame(maxWidth: 680, alignment: .leading)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(.top, 8)
                }
                .font(.callout)
            } else {
                Text(
                    "Without a transaction history these are estimates from what changed between snapshots. "
                        + "Build the weekly history to make them exact."
                )
                .font(.caption)
                .foregroundStyle(.secondary)
            }
        }
    }
}
