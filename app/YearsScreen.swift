import SwiftUI

struct YearsScreen: View {
    let review: YearReview
    var scrolls = true
    @EnvironmentObject private var store: Store
    @State private var addedYears: Set<Int> = []
    @State private var showsWorkings = false

    private var rows: [YearRow] {
        let known = Set(review.rows.map(\.year))
        return (review.rows + addedYears.subtracting(known).map(YearRow.blank)).sorted { $0.year < $1.year }
    }

    private func dollars(_ cents: Int?) -> String {
        guard let cents else { return "" }
        return cents % 100 == 0 ? Format.dollars(cents) : Format.money(cents)
    }

    private func percent(_ basisPoints: Int?) -> String {
        basisPoints.map { String(format: "%.2f%%", Double($0) / 100) } ?? ""
    }

    private func amount(_ row: YearRow, _ field: String, _ figure: YearFigure, width: CGFloat = 104) -> some View {
        EditCell(text: dollars(figure.typed), prompt: figure.filled.map { Format.dollars($0) } ?? "", width: width, isMoney: true) {
            store.setYear(row.year, field: field, value: $0)
        }
        .help(help(figure, Format.money))
    }

    private func help(_ figure: YearFigure, _ show: (Int) -> String) -> String {
        guard let filled = figure.filled else { return "Type a figure" }
        return figure.typed == nil
            ? "Filled in by the app: \(show(filled)). Type to use your own figure"
            : "Yours. The app has \(show(filled)). Clear it to use that instead"
    }

    private var gap: (year: Int, cents: Int)? {
        guard let current = review.rows.last, current.netWorth.typed == nil, current.outside.typed == nil,
            let before = review.rows.dropLast().last, before.year == current.year - 1,
            let typed = before.netWorth.typed, let filled = before.netWorth.filled, abs(typed - filled) >= 100_000
        else { return nil }
        return (before.year, typed - filled)
    }

    private func working(_ title: String, _ body: String) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).fontWeight(.semibold)
            Text(body).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
    }

    private var table: some View {
        Grid(alignment: .trailing, horizontalSpacing: 12, verticalSpacing: 8) {
            GridRow {
                Text("Year").gridColumnAlignment(.leading)
                Text("After-tax income")
                Text("Expenses")
                Text("Contribution").help("Money moved into the account chosen above")
                Text("\(review.broker.isEmpty ? "Portfolio" : review.broker) return")
                    .help("Time-weighted: how the investments did, whatever you put in")
                Text("Outside the app").help("Money the app does not track, such as a bank account. Added to net worth")
                Text("Net worth, year end")
                Text("Change")
                Text("% change")
                Text("Notes").gridColumnAlignment(.leading)
            }
            .font(.caption)
            .foregroundStyle(.secondary)
            ForEach(rows) { row in
                GridRow {
                    Text(String(row.year)).fontWeight(.semibold)
                    amount(row, "income", row.income)
                    amount(row, "expenses", row.expenses)
                    amount(row, "contribution", row.contribution)
                    EditCell(text: percent(row.performance.typed), prompt: percent(row.performance.filled), width: 84) {
                        store.setYear(row.year, field: "performance", value: $0)
                    }
                    .help(help(row.performance) { percent($0) })
                    amount(row, "outside", row.outside)
                    amount(row, "net_worth", row.netWorth, width: 116)
                    Text(row.change.map { Format.signedDollars($0) } ?? "")
                        .foregroundStyle(Palette.tone(row.change ?? 0))
                    Text(row.changeRate.map { String(format: "%+.2f%%", Double($0) / 100) } ?? "")
                        .foregroundStyle(Palette.tone(row.changeRate ?? 0))
                    EditCell(text: row.notes, prompt: "Add a note", width: 250, alignment: .leading) {
                        store.setYear(row.year, field: "notes", value: $0)
                    }
                    .help(row.notes)
                }
            }
        }
        .monospacedDigit()
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 20) {
                HStack(spacing: 12) {
                    Text("Yearly review").font(.title2).fontWeight(.semibold)
                    Spacer()
                    if !review.accounts.isEmpty {
                        Text("Contribution counts").foregroundStyle(.secondary)
                        Picker(
                            "Contribution",
                            selection: Binding(get: { review.account }, set: { store.yearAccount = $0 })
                        ) {
                            ForEach(review.accounts, id: \.self) { Text($0).tag($0) }
                            Text("All taxable accounts").tag("*")
                        }
                        .labelsHidden()
                        .fixedSize()
                        .help("Choose which account's deposits count as your contribution")
                    }
                    Button("Add an earlier year") { addedYears.insert((rows.first?.year ?? 2025) - 1) }
                        .help("Add a row above the first one. It is kept once you type something in it")
                }
                table
                VStack(alignment: .leading, spacing: 6) {
                    if let through = review.rows.last?.filledThrough, !through.isEmpty {
                        Text(
                            "Gray figures are filled in by the app, so far through \(Format.snapshotLabel(through)). "
                                + "Type over any of them to use your own."
                        )
                    }
                    if let gap {
                        Text(
                            "Your \(String(gap.year)) net worth is \(Format.money(abs(gap.cents))) "
                                + "\(gap.cents > 0 ? "more" : "less") than the app had at the end of that year. If it "
                                + "counted money the app does not track, add that under Outside the app this year, so "
                                + "the change compares like with like."
                        )
                        .foregroundStyle(Color.primary)
                    }
                }
                .font(.callout)
                .foregroundStyle(.secondary)
                DisclosureGroup("How these are worked out", isExpanded: $showsWorkings) {
                    VStack(alignment: .leading, spacing: 12) {
                        working(
                            "Contribution",
                            "Deposits less withdrawals of the chosen account since the close of December 31, from your "
                                + "transactions. Money moved to another of your accounts counts as a withdrawal.")
                        working(
                            "Return",
                            "The time-weighted return of every \(review.broker) account together. Each week's earnings "
                                + "are divided by the starting value plus half of that week's deposits, and the weeks "
                                + "are compounded.")
                        working(
                            "Net worth",
                            "Everything in the app at the end of the year, or at the latest snapshot, plus what you "
                                + "typed under Outside the app.")
                    }
                    .frame(maxWidth: 680, alignment: .leading)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(.top, 8)
                }
                .font(.callout)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
