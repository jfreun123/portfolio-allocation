import Charts
import SwiftUI

struct OverTimeScreen: View {
    private let fullHistory: History
    private let flowHistory: History?
    var scrolls = true
    var startDimension = "Total"
    private let fullDays: [Date]
    private let flowDays: [Date]
    @EnvironmentObject private var store: Store
    @State private var chosenDimension = ""
    @State private var shownFunds: Set<String> = []
    @State private var showsRebuildNotes = false
    @State private var pieFocus: String?
    @State private var showsShare = false
    @State private var hidden: Set<String> = []
    @State private var flowAccount = ""
    @State private var selected: Date?
    @Environment(\.colorScheme) private var colorScheme

    private struct Point: Identifiable {
        let date: Date
        let label: String
        let value: Double
        let isEstimate: Bool
        var id: String { "\(label)|\(date.timeIntervalSince1970)" }
    }

    private static let isoDay: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "yyyy-MM-dd"
        formatter.locale = Locale(identifier: "en_US_POSIX")
        return formatter
    }()

    private var dimension: String {
        chosenDimension.isEmpty ? startDimension : chosenDimension
    }

    private var history: History {
        dimension == "Flows" ? flowHistory ?? fullHistory : fullHistory
    }

    private var days: [Date] {
        dimension == "Flows" && flowHistory != nil ? flowDays : fullDays
    }

    init(history: History, flowHistory: History? = nil, scrolls: Bool = true, startDimension: String = "Total") {
        self.fullHistory = history
        self.flowHistory = flowHistory
        self.scrolls = scrolls
        self.startDimension = startDimension
        self.fullDays = history.dates.map { OverTimeScreen.isoDay.date(from: $0) ?? Date() }
        self.flowDays = (flowHistory?.dates ?? []).map { OverTimeScreen.isoDay.date(from: $0) ?? Date() }
    }

    private func title(_ label: String) -> String {
        dimension == "Tax treatment" ? Format.taxType(label) : label
    }

    private var allSeries: [HistorySeries] {
        if dimension == "Total" {
            return [HistorySeries(label: "Total value", values: history.total)]
        }
        if dimension == "Flows" {
            let totals = flowTotals
            let deposits = flowContributed
            let income = flowIncome
            var withDeposits = totals.first ?? 0
            var withIncome = totals.first ?? 0
            var putIn: [Int] = []
            var plusIncome: [Int] = []
            for index in history.dates.indices {
                let deposit = index < deposits.count ? deposits[index] : 0
                withDeposits += deposit
                withIncome += deposit + (index < income.count ? income[index] : 0)
                putIn.append(withDeposits)
                plusIncome.append(withIncome)
            }
            return [
                HistorySeries(label: "Value", values: totals),
                HistorySeries(label: "Starting value plus money put in", values: putIn),
                HistorySeries(label: "…plus dividends and interest", values: plusIncome),
            ] + fundSeries
        }
        let found = history.dimensions.first { $0.name == dimension }?.series ?? []
        return found.filter { series in series.values.contains { $0 != 0 } }
    }

    private func fundLabel(_ fund: BenchmarkLine) -> String {
        "Same money in \(fund.name) (\(fund.symbol))"
    }

    private var fundSeries: [HistorySeries] {
        guard dimension == "Flows", flowAccount.isEmpty else { return [] }
        return history.benchmarks.map { HistorySeries(label: fundLabel($0), values: $0.values) }
    }

    private func isFund(_ label: String) -> Bool {
        fundSeries.contains { $0.label == label }
    }

    private func isHiddenLine(_ label: String) -> Bool {
        isFund(label) ? !shownFunds.contains(label) : hidden.contains(label)
    }

    private func axisMoney(_ dollars: Double) -> String {
        if abs(dollars) >= 1_000_000 { return String(format: "$%.1fM", dollars / 1_000_000) }
        if abs(dollars) >= 1_000 { return String(format: "$%.0fK", dollars / 1_000) }
        return String(format: "$%.0f", dollars)
    }

    private var flowTotals: [Int] {
        guard !flowAccount.isEmpty else { return history.total }
        let accounts = history.dimensions.first { $0.name == "Account" }?.series ?? []
        return accounts.first { $0.label == flowAccount }?.values ?? history.total.map { _ in 0 }
    }

    private var flowContributed: [Int] {
        flowAccount.isEmpty
            ? history.contributed : history.accountFlows.first { $0.label == flowAccount }?.contributed ?? []
    }

    private var flowIncome: [Int] {
        flowAccount.isEmpty ? history.income : history.accountFlows.first { $0.label == flowAccount }?.income ?? []
    }

    private var asShare: Bool {
        showsShare && dimension != "Total" && dimension != "Flows" && dimension != "Monthly" && dimension != "Gains"
    }

    private func amount(_ series: HistorySeries, _ index: Int) -> Double {
        let cents = index < series.values.count ? series.values[index] : 0
        if asShare {
            let total = index < history.total.count ? history.total[index] : 0
            return total == 0 ? 0 : Double(cents) / Double(total) * 100
        }
        return Double(cents) / 100
    }

    private func points(for visible: [HistorySeries]) -> [Point] {
        visible.flatMap { series in
            days.indices.map {
                Point(
                    date: days[$0], label: series.label, value: amount(series, $0),
                    isEstimate: $0 < history.estimated.count && history.estimated[$0])
            }
        }
    }

    private func text(_ value: Double) -> String {
        asShare ? String(format: "%.1f%%", value) : Format.money(Int((value * 100).rounded()))
    }

    private func mixPie(_ visible: [HistorySeries], slot: [String: Int], index: Int) -> some View {
        let isHeld = { (line: HistorySeries) in index < line.values.count && line.values[index] > 0 }
        let held = visible.filter(isHeld)
        return MixPie(
            parts: held.map {
                MixPie.Part(
                    label: $0.label, title: title($0.label), value: $0.values[index],
                    color: Palette.categorical(slot[$0.label] ?? 0, colorScheme))
            },
            wholeTotal: index < history.total.count ? history.total[index] : 0,
            isPartial: held.count < allSeries.filter(isHeld).count, focus: $pieFocus)
    }

    private var nearestIndex: Int? {
        guard let selected, !days.isEmpty else { return nil }
        return days.indices.min {
            abs(days[$0].timeIntervalSince(selected)) < abs(days[$1].timeIntervalSince(selected))
        }
    }

    var body: some View {
        let series = allSeries
        let visible = series.filter { !isHiddenLine($0.label) }
        let slot = Dictionary(series.enumerated().map { ($1.label, $0) }, uniquingKeysWith: { first, _ in first })
        let plotted = points(for: visible)
        let hovered = nearestIndex
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 20) {
                HStack(spacing: 16) {
                    Picker("Show", selection: Binding(get: { dimension }, set: { chosenDimension = $0; hidden = []; pieFocus = nil })) {
                        Text("Total value").tag("Total")
                        Text("Put in vs earned").tag("Flows")
                        Text("Invested per month").tag("Monthly")
                        Text("Gains").tag("Gains")
                        ForEach(history.dimensions.filter { $0.name != "Group" }) {
                            Text("By \($0.name.lowercased())").tag($0.name)
                        }
                    }
                    .pickerStyle(.segmented)
                    .labelsHidden()
                    .fixedSize()
                    if dimension != "Total" && dimension != "Flows" && dimension != "Monthly" && dimension != "Gains" {
                        Picker("Unit", selection: $showsShare) {
                            Text("Dollars").tag(false)
                            Text("Share of portfolio").tag(true)
                        }
                        .pickerStyle(.segmented)
                        .labelsHidden()
                        .fixedSize()
                    }
                    Spacer()
                }

                if dimension == "Monthly" {
                    MonthlyInvestedView(contributions: store.contributions)
                } else if dimension == "Gains" {
                    GainsView(gains: store.gains)
                } else {
                Group {
                HStack(spacing: 12) {
                    Toggle("Weekly detail", isOn: $store.showsWeekly)
                        .toggleStyle(.switch)
                        .help("Fill in the weeks between real snapshots with estimates rebuilt from your transactions")
                    Button(store.isBuildingHistory ? "Building…" : "Build or refresh weekly history") {
                        store.buildWeeklyHistory()
                    }
                    .disabled(store.isBuildingHistory)
                    .help("Fetch a year of transactions and public prices, then rebuild a snapshot for every Friday")
                    if store.isBuildingHistory {
                        ProgressView().controlSize(.small)
                    }
                    Spacer()
                    if dimension == "Flows" {
                        Picker("Accounts", selection: $flowAccount) {
                            Text("All accounts").tag("")
                            ForEach(fullHistory.accountFlows) { Text($0.label).tag($0.label) }
                        }
                        .labelsHidden()
                        .fixedSize()
                        .help("Show every account together or just one")
                        Picker(
                            "Period",
                            selection: Binding(
                                get: { flowHistory == nil ? "All history" : store.flowPeriod },
                                set: { store.flowPeriod = $0; selected = nil })
                        ) {
                            ForEach(store.gains?.periods ?? [], id: \.name) { Text($0.name).tag($0.name) }
                            Text("All history").tag("All history")
                        }
                        .labelsHidden()
                        .fixedSize()
                        .help("Choose how far back this view starts. The periods are the same as on Gains")
                    }
                }
                let estimates = history.estimated.filter { $0 }.count
                Text(
                    history.dates.count < 2
                        ? "One snapshot so far. A line appears once there are two."
                        : "\(history.dates.count - estimates) real snapshots"
                            + (estimates > 0 ? " (dots) and \(estimates) estimates (line only)" : "")
                            + ", \(Format.snapshotLabel(history.dates.first ?? "")) to "
                            + "\(Format.snapshotLabel(history.dates.last ?? ""))"
                )
                .foregroundStyle(.secondary)
                if let result = store.weeklyResult {
                    if !result.mismatches.isEmpty {
                        VStack(alignment: .leading, spacing: 4) {
                            Text(
                                "\(result.mismatches.count) share counts did not rebuild to what you actually held, so "
                                    + "the estimates near them are less reliable."
                            )
                            .foregroundStyle(Palette.critical)
                            ForEach(result.mismatches.prefix(12)) { mismatch in
                                Text(
                                    "\(mismatch.date) · \(mismatch.account) · \(mismatch.symbol): held "
                                        + "\(mismatch.held), rebuilt \(mismatch.rebuilt)"
                                )
                                .monospacedDigit()
                                .foregroundStyle(.secondary)
                            }
                        }
                        .font(.callout)
                    }
                    DisclosureGroup(
                        "Rebuilt \(result.weeks) weeks from \(result.transactions) transactions",
                        isExpanded: $showsRebuildNotes
                    ) {
                        VStack(alignment: .leading, spacing: 4) {
                            if result.mismatches.isEmpty {
                                Text("The transactions account for every share count between your real snapshots.")
                            }
                            ForEach(result.notes, id: \.self) { Text($0) }
                        }
                        .foregroundStyle(.secondary)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .padding(.top, 6)
                    }
                    .font(.callout)
                }

                if dimension == "Flows" {
                    FlowsSummary(
                        history: history, start: flowTotals.first ?? 0, putIn: flowContributed.reduce(0, +),
                        income: flowIncome.reduce(0, +), end: flowTotals.last ?? 0, isWholePortfolio: flowAccount.isEmpty)
                    if flowAccount.isEmpty, let risk = store.risk ?? (scrolls ? nil : history.risk) {
                        RiskTable(risk: risk)
                        if !risk.rows.isEmpty, let swings = store.swings {
                            SwingsTable(swings: swings)
                        }
                    }
                }

                Chart {
                    ForEach(plotted) { point in
                        LineMark(
                            x: .value("Date", point.date), y: .value("Value", point.value),
                            series: .value("Series", point.label)
                        )
                        .lineStyle(
                            StrokeStyle(
                                lineWidth: 2, lineCap: .round, lineJoin: .round,
                                dash: isFund(point.label) ? [6, 5] : []))
                        .foregroundStyle(Palette.categorical(slot[point.label] ?? 0, colorScheme))
                        if !point.isEstimate && !isFund(point.label) {
                            PointMark(x: .value("Date", point.date), y: .value("Value", point.value))
                                .symbolSize(70)
                                .foregroundStyle(Palette.categorical(slot[point.label] ?? 0, colorScheme))
                        }
                    }
                    if let index = hovered {
                        RuleMark(x: .value("Date", days[index]))
                            .lineStyle(StrokeStyle(lineWidth: 1))
                            .foregroundStyle(Color.secondary.opacity(0.6))
                    }
                }
                .chartXSelection(value: $selected)
                .chartYScale(domain: .automatic(includesZero: false))
                .chartYAxis {
                    AxisMarks { value in
                        AxisGridLine().foregroundStyle(Color.secondary.opacity(0.2))
                        AxisValueLabel {
                            if let number = value.as(Double.self) {
                                Text(asShare ? String(format: "%.0f%%", number) : axisMoney(number))
                            }
                        }
                    }
                }
                .chartXAxis {
                    AxisMarks { _ in
                        AxisGridLine().foregroundStyle(Color.secondary.opacity(0.12))
                        AxisValueLabel(format: .dateTime.month(.abbreviated).day().year(.twoDigits))
                    }
                }
                .frame(height: 360)

                let index = hovered ?? (history.dates.count - 1)
                let previous = index - 1
                VStack(alignment: .leading, spacing: 8) {
                    if series.count > 1 {
                        Text("Click a row to hide or show its line. Double-click to show only that one.")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    Text(
                        index >= 0 && index < history.dates.count
                            ? Format.snapshotLabel(history.dates[index])
                                + (index < history.estimated.count && history.estimated[index] ? " · estimated" : "")
                            : ""
                    )
                    .font(.headline)
                    HStack(alignment: .center, spacing: 48) {
                        Grid(alignment: .trailing, horizontalSpacing: 28, verticalSpacing: 7) {
                            GridRow {
                                Text("").frame(maxWidth: .infinity, alignment: .leading).gridColumnAlignment(.leading)
                                Text("Value").frame(maxWidth: .infinity, alignment: .trailing)
                                if dimension != "Flows" {
                                    Text("Share").frame(maxWidth: .infinity, alignment: .trailing)
                                }
                                Text("Since the point before").frame(maxWidth: .infinity, alignment: .trailing)
                            }
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            ForEach(series) { line in
                                let isHidden = isHiddenLine(line.label)
                                let now = index >= 0 && index < line.values.count ? line.values[index] : 0
                                let before = previous >= 0 && previous < line.values.count ? line.values[previous] : now
                                let total = index >= 0 && index < history.total.count ? history.total[index] : 0
                                GridRow {
                                    HStack(spacing: 10) {
                                        RoundedRectangle(cornerRadius: 3)
                                            .fill(Palette.categorical(slot[line.label] ?? 0, colorScheme))
                                            .frame(width: 14, height: 14)
                                        Text(title(line.label)).lineLimit(1).fixedSize()
                                    }
                                    Text(Format.money(now))
                                    if dimension != "Flows" {
                                        Text(Format.percent(now, of: total)).foregroundStyle(.secondary)
                                    }
                                    Text(previous >= 0 ? Format.signed(now - before) : "")
                                        .foregroundStyle(Palette.tone(now - before))
                                }
                                .opacity(isHidden ? 0.3 : pieFocus == nil || pieFocus == line.label ? 1 : 0.45)
                                .onHover { inside in
                                    if inside && dimension != "Total" && dimension != "Flows" && !isHidden {
                                        pieFocus = line.label
                                    } else if pieFocus == line.label {
                                        pieFocus = nil
                                    }
                                }
                                .contentShape(Rectangle())
                                .onTapGesture(count: 2) {
                                    let others = Set(series.map(\.label).filter { !isFund($0) }).subtracting([line.label])
                                    let only: Set<String> = isFund(line.label) ? [line.label] : []
                                    if hidden == others && shownFunds == only {
                                        hidden = []
                                        shownFunds = []
                                    } else {
                                        hidden = others
                                        shownFunds = only
                                    }
                                }
                                .onTapGesture {
                                    if isFund(line.label) {
                                        shownFunds.formSymmetricDifference([line.label])
                                    } else if isHidden {
                                        hidden.remove(line.label)
                                    } else if hidden.count < series.count - 1 {
                                        hidden.insert(line.label)
                                    }
                                }
                                .help("Click to hide or show this line. Double-click to show only this one; double-click again for all.")
                            }
                        }
                        .font(.title3)
                        .monospacedDigit()
                        if dimension != "Total" && dimension != "Flows" && index >= 0 {
                            mixPie(visible, slot: slot, index: index)
                                .frame(maxWidth: .infinity)
                        }
                    }
                }
                }
                }
            }
            .padding(24)
        }
    }
}

struct MonthlyInvestedView: View {
    let contributions: Contributions?
    @Environment(\.colorScheme) private var colorScheme

    private struct Bar: Identifiable {
        let month: Date
        let account: String
        let dollars: Double
        var id: String { "\(account)|\(month.timeIntervalSince1970)" }
    }

    private static let monthParser: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "yyyy-MM"
        formatter.locale = Locale(identifier: "en_US_POSIX")
        return formatter
    }()

    private static let monthLabel: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "MMM yyyy"
        formatter.locale = Locale(identifier: "en_US")
        return formatter
    }()

    var body: some View {
        if let contributions, !contributions.months.isEmpty {
            let months = contributions.months.map { MonthlyInvestedView.monthParser.date(from: $0) ?? Date() }
            let bars = contributions.accounts.flatMap { account in
                months.indices.map {
                    Bar(month: months[$0], account: account.label, dollars: Double(account.values[$0]) / 100)
                }
            }
            let totals = months.indices.map { index in
                contributions.accounts.reduce(0) { $0 + $1.values[index] }
            }
            let grand = totals.reduce(0, +)
            let active = months.count - (totals.firstIndex { $0 != 0 } ?? 0)
            VStack(alignment: .leading, spacing: 20) {
                HStack(alignment: .top, spacing: 16) {
                    StatTile(title: "Put in over \(active) months", value: Format.money(grand))
                    StatTile(title: "Average per month", value: Format.money(grand / max(active, 1)))
                    ForEach(contributions.accounts) { account in
                        StatTile(title: account.label, value: Format.money(account.values.reduce(0, +)))
                    }
                    StatTile(
                        title: "Dividends and interest received",
                        value: Format.money(contributions.income.reduce(0, +)))
                }
                Text(
                    "Deposits and withdrawals from your transaction history, by the account they landed in. A move "
                        + "between two of your own accounts shows as a minus in one and a plus in the other."
                )
                .font(.caption)
                .foregroundStyle(.secondary)

                Chart(bars) { bar in
                    BarMark(
                        x: .value("Month", bar.month, unit: .month), y: .value("Put in", bar.dollars), width: .ratio(0.7)
                    )
                    .foregroundStyle(
                        Palette.categorical(
                            contributions.accounts.firstIndex { $0.label == bar.account } ?? 0, colorScheme))
                }
                .chartYAxis {
                    AxisMarks { value in
                        AxisGridLine().foregroundStyle(Color.secondary.opacity(0.2))
                        AxisValueLabel {
                            if let number = value.as(Double.self) {
                                Text(Format.money(Int(number * 100)))
                            }
                        }
                    }
                }
                .chartXAxis {
                    AxisMarks(values: .stride(by: .month)) { _ in
                        AxisValueLabel(format: .dateTime.month(.abbreviated))
                    }
                }
                .frame(height: 320)

                Grid(alignment: .trailing, horizontalSpacing: 28, verticalSpacing: 7) {
                    GridRow {
                        Text("Month").gridColumnAlignment(.leading)
                        ForEach(contributions.accounts) { account in
                            HStack(spacing: 8) {
                                RoundedRectangle(cornerRadius: 3)
                                    .fill(
                                        Palette.categorical(
                                            contributions.accounts.firstIndex { $0.label == account.label } ?? 0,
                                            colorScheme)
                                    )
                                    .frame(width: 12, height: 12)
                                Text(account.label)
                            }
                        }
                        Text("Total put in")
                        Text("Dividends and interest")
                    }
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    ForEach(Array(months.indices.reversed()), id: \.self) { index in
                        GridRow {
                            Text(MonthlyInvestedView.monthLabel.string(from: months[index]))
                            ForEach(contributions.accounts) { account in
                                Text(account.values[index] == 0 ? "" : Format.money(account.values[index]))
                            }
                            Text(Format.money(totals[index])).fontWeight(.semibold)
                            Text(Format.money(contributions.income[index])).foregroundStyle(.secondary)
                        }
                        let year = contributions.months[index].prefix(4)
                        if index == 0 || contributions.months[index - 1].prefix(4) != year {
                            let inYear = months.indices.filter { contributions.months[$0].prefix(4) == year }
                            Divider()
                            GridRow {
                                Text("\(String(year)) total")
                                ForEach(contributions.accounts) { account in
                                    Text(Format.money(inYear.reduce(0) { $0 + account.values[$1] }))
                                }
                                Text(Format.money(inYear.reduce(0) { $0 + totals[$1] }))
                                Text(Format.money(inYear.reduce(0) { $0 + contributions.income[$1] }))
                                    .foregroundStyle(.secondary)
                            }
                            .fontWeight(.semibold)
                            .padding(.bottom, 10)
                        }
                    }
                }
                .font(.title3)
                .monospacedDigit()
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
