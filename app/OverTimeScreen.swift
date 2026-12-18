import Charts
import SwiftUI

struct OverTimeScreen: View {
    let history: History
    var scrolls = true
    var startDimension = "Total"
    @State private var chosenDimension = ""
    @State private var showsShare = false
    @State private var focus = ""
    @State private var selected: Date?
    @Environment(\.colorScheme) private var colorScheme

    private struct Point: Identifiable {
        let date: Date
        let label: String
        let value: Double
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

    private var days: [Date] {
        history.dates.map { OverTimeScreen.isoDay.date(from: $0) ?? Date() }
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

    private var shown: [HistorySeries] {
        focus.isEmpty ? allSeries : allSeries.filter { $0.label == focus }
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

    private var points: [Point] {
        shown.flatMap { series in
            days.indices.map { Point(date: days[$0], label: series.label, value: amount(series, $0)) }
        }
    }

    private func color(_ label: String) -> Color {
        Palette.categorical(allSeries.firstIndex { $0.label == label } ?? 0, colorScheme)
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
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 20) {
                HStack(spacing: 16) {
                    Picker("Show", selection: Binding(get: { dimension }, set: { chosenDimension = $0; focus = "" })) {
                        Text("Total value").tag("Total")
                        Text("Put in vs earned").tag("Flows")
                        ForEach(history.dimensions) { Text("By \($0.name.lowercased())").tag($0.name) }
                    }
                    .pickerStyle(.segmented)
                    .labelsHidden()
                    .fixedSize()
                    if dimension != "Total" && dimension != "Flows" {
                        Picker("Series", selection: $focus) {
                            Text("All").tag("")
                            ForEach(allSeries) { Text(title($0.label)).tag($0.label) }
                        }
                        .labelsHidden()
                        .fixedSize()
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

                Text(
                    history.dates.count < 2
                        ? "One snapshot so far. A line appears once there are two."
                        : "\(history.dates.count) snapshots, \(Format.snapshotLabel(history.dates.first ?? "")) to "
                            + "\(Format.snapshotLabel(history.dates.last ?? ""))"
                )
                .foregroundStyle(.secondary)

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
                    ForEach(points) { point in
                        LineMark(
                            x: .value("Date", point.date), y: .value("Value", point.value),
                            series: .value("Series", point.label)
                        )
                        .lineStyle(StrokeStyle(lineWidth: 2, lineCap: .round, lineJoin: .round))
                        .foregroundStyle(color(point.label))
                        PointMark(x: .value("Date", point.date), y: .value("Value", point.value))
                            .symbolSize(70)
                            .foregroundStyle(color(point.label))
                    }
                    if let index = nearestIndex {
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

                let index = nearestIndex ?? (history.dates.count - 1)
                let previous = index - 1
                VStack(alignment: .leading, spacing: 8) {
                    Text(index >= 0 && index < history.dates.count ? Format.snapshotLabel(history.dates[index]) : "")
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
                        ForEach(shown) { series in
                            let now = index >= 0 && index < series.values.count ? series.values[index] : 0
                            let before = previous >= 0 && previous < series.values.count ? series.values[previous] : now
                            let total = index >= 0 && index < history.total.count ? history.total[index] : 0
                            GridRow {
                                HStack(spacing: 10) {
                                    RoundedRectangle(cornerRadius: 3).fill(color(series.label))
                                        .frame(width: 14, height: 14)
                                    Text(title(series.label))
                                }
                                Text(Format.money(now))
                                Text(Format.percent(now, of: total)).foregroundStyle(.secondary)
                                Text(previous >= 0 ? Format.signed(now - before) : "")
                                    .foregroundStyle(Palette.tone(now - before))
                            }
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
