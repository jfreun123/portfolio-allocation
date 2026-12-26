import Charts
import SwiftUI

struct LuckView: View {
    let path: LifePath
    let names: [String]
    let color: Color
    let inTodaysDollars: Bool
    let choose: (String) -> Void
    @State private var hoveredBin: Int?
    @State private var hoveredAge: Int?

    private var bins: [EndingBin] { inTodaysDollars ? path.endingsToday : path.endings }
    private var lastAge: Int { path.years.last?.age ?? 0 }
    private var firstAge: Int { path.years.first?.age ?? 0 }

    private func worth(_ year: SampleYear) -> Int { inTodaysDollars ? year.netWorthToday : year.netWorth }

    private func short(_ cents: Int) -> String {
        let dollars = Double(abs(cents)) / 100
        let sign = cents < 0 ? "-" : ""
        func trimmed(_ number: Double) -> String {
            number >= 100 || number == number.rounded() ? String(format: "%.0f", number) : String(format: "%.1f", number)
        }
        if dollars >= 1_000_000_000 { return "\(sign)$\(trimmed(dollars / 1_000_000_000))B" }
        if dollars >= 1_000_000 { return "\(sign)$\(trimmed(dollars / 1_000_000))M" }
        if dollars >= 1_000 { return "\(sign)$\(trimmed(dollars / 1_000))K" }
        return "\(sign)$\(trimmed(dollars))"
    }

    private func percent(_ share: Int) -> String {
        String(format: "%.1f%%", Double(share) / 100)
    }

    private func growth(_ rate: Int) -> String {
        String(format: "%+.0f%%", Double(rate) / 100)
    }

    private func label(_ bin: EndingBin) -> String {
        if bin.hasRunOut { return "ran out of money" }
        return bin.to == 0 ? "ended with \(short(bin.from)) or more" : "ended with \(short(bin.from)) to \(short(bin.to))"
    }

    private var binNote: String {
        if let hoveredBin, bins.indices.contains(hoveredBin) {
            return "\(percent(bins[hoveredBin].share)) \(label(bins[hoveredBin]))"
        }
        return "The last bar holds everything above it. Hover over a bar for its range."
    }

    private var goalPosition: Double? {
        guard path.goal > 0, let end = path.years.last else { return nil }
        let goal = inTodaysDollars ? path.goalToday - end.assetsToday : path.goal - end.assets
        let offset = bins.first?.hasRunOut == true ? 1 : 0
        guard bins.count > offset + 1, bins[offset].to > 0 else { return nil }
        let position = Double(max(goal, 0)) / Double(bins[offset].to)
        return min(Double(offset) + position, Double(bins.count))
    }

    private var histogram: some View {
        let ticks = bins.indices.filter { !bins[$0].hasRunOut && ($0 - (bins[0].hasRunOut ? 1 : 0)) % 4 == 0 }
        return VStack(alignment: .leading, spacing: 8) {
            Text("Net worth at \(lastAge), by share of simulations").font(.headline)
            Chart {
                ForEach(bins.indices, id: \.self) { index in
                    RectangleMark(
                        xStart: .value("From", Double(index) + 0.05), xEnd: .value("To", Double(index) + 0.95),
                        yStart: .value("Share", 0.0), yEnd: .value("Share", Double(bins[index].share) / 100)
                    )
                    .foregroundStyle(bins[index].hasRunOut ? Palette.critical : color)
                    .opacity(hoveredBin == nil || hoveredBin == index ? 1 : 0.45)
                }
                if let goalPosition {
                    RuleMark(x: .value("Goal", goalPosition))
                        .lineStyle(StrokeStyle(lineWidth: 1.5, dash: [4, 3]))
                        .foregroundStyle(Color.primary)
                        .annotation(position: .topTrailing, alignment: .leading, overflowResolution: .init(x: .fit, y: .fit)) {
                            Text("Goal to leave: \(percent(path.leaves)) reach it").font(.callout)
                        }
                }
            }
            .chartXScale(domain: 0...Double(max(bins.count, 1)))
            .chartXAxis {
                AxisMarks(values: ticks.map(Double.init)) { value in
                    AxisTick()
                    AxisValueLabel(anchor: .top) {
                        if let edge = value.as(Double.self), bins.indices.contains(Int(edge)) {
                            Text(short(bins[Int(edge)].from))
                        }
                    }
                }
            }
            .chartYAxis {
                AxisMarks(position: .leading) { value in
                    AxisGridLine().foregroundStyle(Color.secondary.opacity(0.2))
                    AxisValueLabel {
                        if let share = value.as(Double.self) { Text(String(format: "%g%%", share)) }
                    }
                }
            }
            .chartOverlay { proxy in
                GeometryReader { geometry in
                    Rectangle().fill(.clear).contentShape(Rectangle())
                        .onContinuousHover { phase in
                            guard case .active(let point) = phase, let frame = proxy.plotFrame else {
                                hoveredBin = nil
                                return
                            }
                            let position: Double? = proxy.value(atX: point.x - geometry[frame].origin.x)
                            hoveredBin = position.flatMap { $0 >= 0 && Int($0) < bins.count ? Int($0) : nil }
                        }
                }
            }
            .frame(height: 220)
            HStack(spacing: 16) {
                if let first = bins.first, first.hasRunOut {
                    HStack(spacing: 6) {
                        RoundedRectangle(cornerRadius: 2).fill(Palette.critical).frame(width: 10, height: 10)
                        Text("Ran out of money: \(percent(first.share))")
                    }
                }
                Text(binNote).foregroundStyle(.secondary)
            }
            .font(.callout)
            .monospacedDigit()
        }
    }

    private func meaning(_ name: String) -> String {
        switch name {
        case "Worst": return "The simulation that ended lowest, out of 5,000"
        case "Median": return "Half of the simulations ended lower than this one, half higher"
        case "Average": return "The simulation that ended closest to the average. A few huge results pull the average above the median"
        default: return "The simulation that ended highest, out of 5,000"
        }
    }

    private func story(_ run: SampleRun) -> String {
        let lived = run.years.dropFirst().filter { $0.age <= run.runsOut ?? lastAge }
        guard let worst = lived.min(by: { $0.growth < $1.growth }) else { return "" }
        let crashes = lived.filter { $0.growth <= -2_000 }.count
        let count = crashes == 0 ? "No years below -20%" : crashes == 1 ? "1 year below -20%" : "\(crashes) years below -20%"
        return "\(count). Hardest year: \(growth(worst.growth)) at \(worst.age)."
    }

    private func sample(_ run: SampleRun) -> some View {
        let shown = run.years.filter { $0.age <= run.runsOut ?? lastAge }
        let hovered = hoveredAge.flatMap { age in shown.first { $0.age == age } }
        return VStack(alignment: .leading, spacing: 6) {
            Text(run.name).font(.headline)
            Group {
                if let hovered {
                    Text("\(short(max(worth(hovered), 0))) at \(hovered.age), \(growth(hovered.growth)) that year")
                } else if let age = run.runsOut {
                    Text("Runs out at \(age)").foregroundStyle(Palette.critical)
                } else {
                    Text("Ends with \(short(run.years.last.map(worth) ?? 0))")
                }
            }
            .lineLimit(1)
            Chart {
                ForEach(shown) { year in
                    LineMark(x: .value("Age", year.age), y: .value("Net worth", Double(max(worth(year), 0)) / 100))
                        .foregroundStyle(color)
                        .lineStyle(StrokeStyle(lineWidth: 2, lineJoin: .round))
                }
                if let hovered {
                    RuleMark(x: .value("Age", hovered.age)).foregroundStyle(Color.secondary.opacity(0.5))
                }
            }
            .chartXSelection(value: $hoveredAge)
            .chartXScale(domain: firstAge...max(lastAge, firstAge + 1))
            .chartXAxis(.hidden)
            .chartYAxis {
                AxisMarks(position: .leading, values: .automatic(desiredCount: 3)) { value in
                    AxisGridLine().foregroundStyle(Color.secondary.opacity(0.2))
                    AxisValueLabel {
                        if let dollars = value.as(Double.self) {
                            Text(short(Int(dollars * 100))).frame(width: 40, alignment: .trailing)
                        }
                    }
                }
            }
            .frame(height: 120)
            Chart {
                ForEach(shown.dropFirst()) { year in
                    BarMark(
                        x: .value("Age", year.age), y: .value("Growth", min(max(Double(year.growth) / 100, -60), 60)),
                        width: .fixed(2)
                    )
                    .foregroundStyle(year.growth < 0 ? Palette.critical : Palette.good)
                }
            }
            .chartXSelection(value: $hoveredAge)
            .chartXScale(domain: firstAge...max(lastAge, firstAge + 1))
            .chartYScale(domain: -60...60)
            .chartXAxis {
                AxisMarks(values: .automatic(desiredCount: 4)) { value in
                    AxisValueLabel {
                        if let age = value.as(Int.self) { Text("\(age)") }
                    }
                }
            }
            .chartYAxis {
                AxisMarks(position: .leading, values: [-50, 0, 50]) { value in
                    AxisGridLine().foregroundStyle(Color.secondary.opacity(0.2))
                    AxisValueLabel {
                        if let rate = value.as(Int.self) { Text("\(rate)%").frame(width: 40, alignment: .trailing) }
                    }
                }
            }
            .frame(height: 90)
            Text(story(run)).font(.caption).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
        .monospacedDigit()
        .frame(maxWidth: .infinity, alignment: .topLeading)
        .help(meaning(run.name))
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            HStack(spacing: 12) {
                Text("Market luck").font(.title2).fontWeight(.semibold)
                Picker("Path", selection: Binding(get: { path.name }, set: { choose($0) })) {
                    ForEach(names, id: \.self) { Text($0).tag($0) }
                }
                .labelsHidden()
                .fixedSize()
                .help("Choose which path to look at")
                Text("5,000 simulations, \(inTodaysDollars ? "in today's dollars" : "in future dollars")")
                    .foregroundStyle(.secondary)
            }
            histogram
            VStack(alignment: .leading, spacing: 10) {
                Text("Four of those simulations: net worth, and what the market did each year").font(.headline)
                HStack(alignment: .top, spacing: 24) {
                    ForEach(path.samples) { sample($0) }
                }
                Text("Each has its own dollar scale. Growth is after tax. The bars stop at 60% either way.")
                    .font(.caption).foregroundStyle(.secondary)
            }
        }
    }
}
