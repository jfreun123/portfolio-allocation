import Charts
import SwiftUI

struct LifeChart: View {
    let life: Life
    let plan: LifeStep?
    let events: [Int: String]
    let color: Color
    let dollars: Dollars
    @Binding var opened: String

    private struct Point: Identifiable {
        let isPlan: Bool
        let age: Int
        let dollars: Double
        var id: String { "\(isPlan)-\(age)" }
    }

    private func points(_ step: LifeStep?, isPlan: Bool) -> [Point] {
        (step?.years ?? []).map { Point(isPlan: isPlan, age: $0.age, dollars: Double($0.savings(in: dollars)) / 100) }
    }

    private var notes: [Int: ChartNote] {
        let unchanged = Dictionary((life.steps.first?.years ?? []).map { ($0.age, $0.savings(in: dollars)) }, uniquingKeysWith: { $1 })
        let notes = (plan?.years ?? []).map { year in
            let other = life.isChanged ? unchanged[year.age].map { "\(LifeText.short($0)) if nothing changed" } : nil
            return (year.age, ChartNote(
                title: "\(LifeText.short(year.savings(in: dollars))) at \(year.age), \(dollars == .today ? "in today's money" : "in actual dollars")",
                detail: [other, events[year.age]].compactMap { $0 }.joined(separator: "\n")))
        }
        return Dictionary(notes, uniquingKeysWith: { $1 })
    }

    private func open(at age: Int) {
        let distance = { (step: LifeStep) in abs(life.start(step) - age) }
        let near = life.steps.dropFirst().filter { distance($0) <= 1 }
        guard let closest = near.map(distance).min() else { return }
        let names = near.filter { distance($0) == closest }.map(\.decision)
        let next = names.firstIndex(of: opened).map { ($0 + 1) % names.count } ?? 0
        opened = names[next]
    }

    var body: some View {
        let points = points(life.isChanged ? life.steps.first : nil, isPlan: false) + points(plan, isPlan: true)
        let amounts = points.map(\.dollars)
        let top = max(amounts.max() ?? 0, 1) * 1.05
        let bottom = min(amounts.min() ?? 0, 0) * 1.05
        let first = life.firstAge
        let last = max(life.lastAge, first + 1)
        return Chart {
            ForEach(points) { point in
                LineMark(
                    x: .value("Age", point.age), y: .value("Net worth", point.dollars),
                    series: .value("Step", point.isPlan ? 1 : 0)
                )
                .lineStyle(StrokeStyle(lineWidth: point.isPlan ? 3 : 2, lineCap: .round, lineJoin: .round))
                .foregroundStyle(point.isPlan ? color : Color.secondary.opacity(0.45))
            }
            ForEach(life.steps.dropFirst(), id: \.decision) { step in
                if let year = plan?.years.first(where: { $0.age == life.start(step) }) {
                    PointMark(x: .value("Age", year.age), y: .value("Net worth", Double(year.savings(in: dollars)) / 100))
                        .symbolSize(step.decision == opened ? 190 : 60)
                        .foregroundStyle(color)
                }
            }
        }
        .chartOverlay { proxy in
            ChartHover(proxy: proxy, ages: first...last, notes: notes, select: open)
        }
        .chartXScale(domain: first...last)
        .chartYScale(domain: bottom...top)
        .chartYAxis {
            AxisMarks { value in
                AxisGridLine().foregroundStyle(Color.secondary.opacity(0.2))
                AxisValueLabel {
                    if let dollars = value.as(Double.self) { Text(LifeText.short(Int(dollars * 100))) }
                }
            }
        }
        .chartXAxis {
            AxisMarks { value in
                AxisValueLabel {
                    if let age = value.as(Int.self) { Text("Age \(age)") }
                }
            }
        }
        .frame(height: 280)
    }
}

struct ChartLegend: View {
    let life: Life
    let plan: LifeStep?
    let color: Color
    let dollars: Dollars
    var isTicked = false

    private func key(_ name: String, _ step: LifeStep?, _ line: Color, help: String) -> some View {
        HStack(spacing: 7) {
            Capsule().fill(line).frame(width: 24, height: 3)
            Text(name)
            Text(LifeText.short(step?.years.last?.savings(in: dollars) ?? 0)).foregroundStyle(.secondary)
        }
        .lineLimit(1)
        .help(help)
    }

    var body: some View {
        HStack(spacing: 24) {
            key(isTicked ? "With what you ticked" : life.isChanged ? "Your plan" : "Life as it is now", plan, color, help: "Every decision that is switched on")
            if life.isChanged {
                key("If nothing changed", life.steps.first, Color.secondary.opacity(0.45), help: "What you do now, with no decisions, all the way to \(life.lastAge)")
            }
        }
        .font(.callout)
        .monospacedDigit()
        .frame(height: 18)
    }
}
