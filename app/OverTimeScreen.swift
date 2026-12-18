import Charts
import SwiftUI

struct OverTimeScreen: View {
    let history: History
    var scrolls = true
    var startDimension = "Total"
    private let days: [Date]
    @EnvironmentObject private var store: Store
    @State private var chosenDimension = ""
    @State private var showsShare = false
    @State private var hidden: Set<String> = []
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

    init(history: History, scrolls: Bool = true, startDimension: String = "Total") {
        self.history = history
        self.scrolls = scrolls
        self.startDimension = startDimension
        self.days = history.dates.map { OverTimeScreen.isoDay.date(from: $0) ?? Date() }
    }

    private func title(_ label: String) -> String {
        dimension == "Tax treatment" ? Format.taxType(label) : label
    }

    private var allSeries: [HistorySeries] {
        if dimension == "Total" {
            return [HistorySeries(label: "Total value", values: history.total)]
        }
        if dimension == "Flows" {
            var running = history.total.first ?? 0
            var putIn: [Int] = []
            for index in history.dates.indices {
                running += index < history.contributed.count ? history.contributed[index] : 0
                putIn.append(running)
            }
            return [
                HistorySeries(label: "Total value", values: history.total),
                HistorySeries(label: "What you started with plus what you put in", values: putIn),
            ]
        }
        let found = history.dimensions.first { $0.name == dimension }?.series ?? []
        return found.filter { series in series.values.contains { $0 != 0 } }
    }

    private var asShare: Bool {
        showsShare && dimension != "Total" && dimension != "Flows"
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

    private var nearestIndex: Int? {
        guard let selected, !days.isEmpty else { return nil }
        return days.indices.min {
            abs(days[$0].timeIntervalSince(selected)) < abs(days[$1].timeIntervalSince(selected))
        }
    }

    var body: some View {
        let series = allSeries
        let visible = series.filter { !hidden.contains($0.label) }
        let slot = Dictionary(series.enumerated().map { ($1.label, $0) }, uniquingKeysWith: { first, _ in first })
        let plotted = points(for: visible)
        let hovered = nearestIndex
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 20) {
                HStack(spacing: 16) {
                    Picker("Show", selection: Binding(get: { dimension }, set: { chosenDimension = $0; hidden = [] })) {
                        Text("Total value").tag("Total")
                        Text("Put in vs earned").tag("Flows")
                        ForEach(history.dimensions) { Text("By \($0.name.lowercased())").tag($0.name) }
                    }
                    .pickerStyle(.segmented)
                    .labelsHidden()
                    .fixedSize()
                    if dimension != "Total" && dimension != "Flows" {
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

                HStack(spacing: 12) {
                    Toggle("Weekly detail", isOn: $store.showsWeekly)
                        .toggleStyle(.switch)
                    Button(store.isBuildingHistory ? "Building…" : "Build or refresh weekly history") {
                        store.buildWeeklyHistory()
                    }
                    .disabled(store.isBuildingHistory)
                    .help("Fetch a year of transactions and public prices, then rebuild a snapshot for every Friday")
                    if store.isBuildingHistory {
                        ProgressView().controlSize(.small)
                    }
                    Spacer()
                }
                let estimates = history.estimated.filter { $0 }.count
                Text(
                    history.dates.count < 2
                        ? "One snapshot so far. A line appears once there are two."
                        : "\(history.dates.count - estimates) real snapshots"
                            + (estimates > 0 ? " (dots) and \(estimates) weekly estimates (line only)" : "")
                            + ", \(Format.snapshotLabel(history.dates.first ?? "")) to "
                            + "\(Format.snapshotLabel(history.dates.last ?? ""))"
                )
                .foregroundStyle(.secondary)
                if let result = store.weeklyResult {
                    VStack(alignment: .leading, spacing: 4) {
                        Text(
                            "Rebuilt \(result.weeks) weeks from \(result.transactions) transactions. "
                                + (result.mismatches.isEmpty
                                    ? "The transactions account for every share count between your real snapshots."
                                    : "\(result.mismatches.count) share counts did not rebuild to what you actually "
                                        + "held, so the estimates near them are less reliable.")
                        )
                        .foregroundStyle(result.mismatches.isEmpty ? Palette.good : Palette.critical)
                        ForEach(result.mismatches.prefix(12)) { mismatch in
                            Text(
                                "\(mismatch.date) · \(mismatch.account) · \(mismatch.symbol): held \(mismatch.held), "
                                    + "rebuilt \(mismatch.rebuilt)"
                            )
                            .monospacedDigit()
                        }
                        ForEach(result.notes, id: \.self) { Text($0) }
                    }
                    .font(.callout)
                    .foregroundStyle(.secondary)
                }

                if dimension == "Flows" {
                    let last = history.dates.count - 1
                    let putIn = history.contributed.reduce(0, +)
                    let earned = history.earned.reduce(0, +)
                    let unclassified = history.unclassified.reduce(0, +)
                    let rate = last >= 0 && last < history.cumulativeReturn.count ? history.cumulativeReturn[last] : 0
                    HStack(alignment: .top, spacing: 16) {
                        StatTile(title: "Started with", value: Format.money(history.total.first ?? 0))
                        StatTile(title: "Put in since", value: Format.signed(putIn))
                        VStack(alignment: .leading, spacing: 4) {
                            Text("Earned since").font(.caption).foregroundStyle(.secondary)
                            Text(Format.signed(earned)).font(.title3).monospacedDigit()
                                .foregroundStyle(Palette.tone(earned))
                        }
                        .frame(maxWidth: .infinity, alignment: .leading)
                        VStack(alignment: .leading, spacing: 4) {
                            Text("Return on your money").font(.caption).foregroundStyle(.secondary)
                            Text(String(format: "%+.2f%%", Double(rate) / 100)).font(.title3).monospacedDigit()
                                .foregroundStyle(Palette.tone(rate))
                        }
                        .frame(maxWidth: .infinity, alignment: .leading)
                        if unclassified != 0 {
                            StatTile(title: "Not yet classified", value: Format.signed(unclassified))
                        }
                    }
                    Text(
                        "Put in is what you bought, sold and moved as cash; earned is price movement plus reinvested "
                            + "dividends. A purchase is valued at the next snapshot's price, so the split is "
                            + "approximate when snapshots are far apart."
                    )
                    .font(.caption)
                    .foregroundStyle(.secondary)
                }

                Chart {
                    ForEach(plotted) { point in
                        LineMark(
                            x: .value("Date", point.date), y: .value("Value", point.value),
                            series: .value("Series", point.label)
                        )
                        .lineStyle(StrokeStyle(lineWidth: 2, lineCap: .round, lineJoin: .round))
                        .foregroundStyle(Palette.categorical(slot[point.label] ?? 0, colorScheme))
                        if !point.isEstimate {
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
                                Text(asShare ? String(format: "%.0f%%", number) : Format.money(Int(number * 100)))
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
                    Grid(alignment: .trailing, horizontalSpacing: 28, verticalSpacing: 7) {
                        GridRow {
                            Text("").gridColumnAlignment(.leading)
                            Text("Value")
                            Text("Share")
                            Text("Since the snapshot before")
                        }
                        .font(.caption)
                        .foregroundStyle(.secondary)
                        ForEach(series) { line in
                            let isHidden = hidden.contains(line.label)
                            let now = index >= 0 && index < line.values.count ? line.values[index] : 0
                            let before = previous >= 0 && previous < line.values.count ? line.values[previous] : now
                            let total = index >= 0 && index < history.total.count ? history.total[index] : 0
                            GridRow {
                                HStack(spacing: 10) {
                                    RoundedRectangle(cornerRadius: 3)
                                        .fill(Palette.categorical(slot[line.label] ?? 0, colorScheme))
                                        .frame(width: 14, height: 14)
                                    Text(title(line.label))
                                }
                                Text(Format.money(now))
                                Text(Format.percent(now, of: total)).foregroundStyle(.secondary)
                                Text(previous >= 0 ? Format.signed(now - before) : "")
                                    .foregroundStyle(Palette.tone(now - before))
                            }
                            .opacity(isHidden ? 0.3 : 1)
                            .contentShape(Rectangle())
                            .onTapGesture(count: 2) {
                                let others = Set(series.map(\.label)).subtracting([line.label])
                                hidden = hidden == others ? [] : others
                            }
                            .onTapGesture {
                                if isHidden {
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
                }
            }
            .padding(24)
        }
    }
}
