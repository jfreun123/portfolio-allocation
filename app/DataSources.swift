import SwiftUI

struct DataSourcesScreen: View {
    let overview: Overview
    var scrolls = true

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            DataSources(overview: overview)
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(24)
        }
    }
}

struct DataSources: View {
    let overview: Overview

    private let path: [(title: String, detail: String)] = [
        ("Your brokerages", "Schwab, Fidelity"),
        ("SnapTrade", "read-only link"),
        ("Data folder", "plain files on this Mac"),
        ("Engine", "totals, changes, checks"),
        ("Screens and PDF", "what you see"),
    ]

    private struct Source: Identifiable {
        let name: String
        let covers: String
        let gives: [String]
        let lacks: [String]
        let kept: String
        let feeds: String
        var id: String { name }
    }

    private var brokers: String {
        var names: [String] = []
        for account in overview.accounts {
            let entry = "\(account.broker) \(account.name)"
            if !names.contains(entry) {
                names.append(entry)
            }
        }
        return names.joined(separator: ", ")
    }

    private var sources: [Source] {
        [
            Source(
                name: "SnapTrade, holdings",
                covers: "Read-only link to your brokerages: \(brokers).",
                gives: [
                    "Every position: symbol, name, share count, price, cost basis",
                    "Each account's cash balance",
                    "Each account's total as the broker states it",
                ],
                lacks: ["Tax lots", "Prices older than the moment of the sync"],
                kept: "snapshots/, sources/",
                feeds: "Holdings, Allocation, Changes, the broker-total accuracy check"),
            Source(
                name: "YNAB",
                covers: "Optional. Your own YNAB plan, read when you choose “Fill in from YNAB” under What I want.",
                gives: [
                    "Spending in each category for the last 12 full months",
                    "Income marked Ready to Assign in the same months",
                ],
                lacks: ["Which categories are saving rather than spending. You confirm that before anything changes"],
                kept: "Only the budget you accept, in life.csv",
                feeds: "The budget under What I want"),
            Source(
                name: "SnapTrade, transactions",
                covers: "Activity in the same accounts. Each refresh asks for the last year and adds it to what is already stored.",
                gives: [
                    "Date, account, symbol, type, units and dollar amount of each transaction",
                    "Types: buy, sell, dividend, interest, capital gain, fee, transfer or contribution",
                    "The broker's own description of each transaction",
                ],
                lacks: [
                    "Who paid a retirement-plan contribution. Fidelity describes every one as "
                        + "\"contribution\" and the fund's name, whether the money is yours or your employer's",
                    "Anything from more than a year before your first refresh",
                ],
                kept: "history/transactions.csv",
                feeds: "Money you put in, Dividends and interest, Invested per month, weekly estimates"),
            Source(
                name: "Broker positions file",
                covers: "A Schwab or Fidelity export you drag onto the app, instead of a sync.",
                gives: ["The same position details as a sync, as of the file's date"],
                lacks: ["Transactions"],
                kept: "snapshots/, sources/",
                feeds: "The same screens as a sync, and the position-by-position check on Accuracy"),
            Source(
                name: "Yahoo Finance",
                covers: "Public prices. Only ticker symbols are sent, never amounts or account details.",
                gives: [
                    "Daily closing price of each symbol you hold or held",
                    "Dividend-adjusted daily price of the comparison funds: "
                        + Prices.benchmarks.map(\.symbol).joined(separator: ", "),
                    "The same for a Treasury bill fund (\(Prices.riskFree.symbol)), used as the risk-free rate",
                ],
                lacks: ["Retirement-plan funds with no public ticker; those are priced from your own trades"],
                kept: "history/prices.csv, history/benchmarks.csv",
                feeds: "Weekly estimates between real snapshots, the index fund and risk comparisons"),
            Source(
                name: "You",
                covers: "What no outside source knows.",
                gives: [
                    "The label on each security and the tax treatment of each account",
                    "Your review of each change between snapshots",
                ],
                lacks: [],
                kept: "securities.csv, categories.csv, accounts.csv, reconciliations/",
                feeds: "Every rollup by label, group and tax treatment; the reconciled status"),
            Source(
                name: "Worked out by the app",
                covers: "Nothing here is fetched. It is calculated from the sources above.",
                gives: [
                    "Weekly estimates: your latest snapshot with later transactions undone, at that week's prices",
                    "Price moves, both return figures and what the same money would be worth in an index fund",
                    "Volatility, Sharpe, Sortino, worst drop and beta, and which holdings caused the swings, from weekly returns",
                    "The accuracy checks",
                ],
                lacks: [],
                kept: "estimates/",
                feeds: "Over time, Accuracy"),
        ]
    }

    private func list(_ title: String, _ items: [String]) -> some View {
        VStack(alignment: .leading, spacing: 3) {
            Text(title).font(.caption).foregroundStyle(.secondary)
            ForEach(items, id: \.self) { item in
                HStack(alignment: .firstTextBaseline, spacing: 6) {
                    Text("•").foregroundStyle(.tertiary)
                    Text(item).fixedSize(horizontal: false, vertical: true)
                }
            }
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Where your data comes from").font(.title2).fontWeight(.semibold)
            HStack(spacing: 8) {
                ForEach(path.indices, id: \.self) { index in
                    if index > 0 {
                        Image(systemName: "arrow.right").foregroundStyle(.tertiary)
                    }
                    VStack(alignment: .leading, spacing: 2) {
                        Text(path[index].title).fontWeight(.semibold)
                        Text(path[index].detail).font(.caption).foregroundStyle(.secondary)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(.horizontal, 12)
                    .padding(.vertical, 8)
                    .background(RoundedRectangle(cornerRadius: 8).stroke(Color.secondary.opacity(0.35)))
                }
            }
            Text("Public prices from Yahoo Finance and your own labels and reviews also go into the data folder. Nothing leaves this Mac except the ticker symbols sent to Yahoo and the requests to SnapTrade and, if you connect it, YNAB.")
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
            Text("Each source, what it gives, and what it cannot tell you:")
                .foregroundStyle(.secondary)
            TwoColumns(items: sources, minWidth: 500, spacing: 16, rowSpacing: 16, leads: false) { source in
                VStack(alignment: .leading, spacing: 8) {
                    Text(source.name).font(.title3).fontWeight(.semibold)
                    Text(source.covers).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                    list("What you get", source.gives)
                    if !source.lacks.isEmpty {
                        list("What it does not tell you", source.lacks)
                    }
                    HStack(alignment: .firstTextBaseline, spacing: 24) {
                        VStack(alignment: .leading, spacing: 3) {
                            Text("Kept in").font(.caption).foregroundStyle(.secondary)
                            Text(source.kept).monospaced()
                        }
                        VStack(alignment: .leading, spacing: 3) {
                            Text("Used for").font(.caption).foregroundStyle(.secondary)
                            Text(source.feeds).fixedSize(horizontal: false, vertical: true)
                        }
                    }
                }
                .padding(14)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(RoundedRectangle(cornerRadius: 8).fill(Color.secondary.opacity(0.07)))
            }
        }
    }
}
