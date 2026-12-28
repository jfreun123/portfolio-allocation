import Charts
import SwiftUI

struct ReplayYearsView: View {
    let years: [ReplayYear]
    let retiresAt: Int
    let lastsTo: Int

    private var lived: [ReplayYear] { Array(years.prefix { !$0.isBroke }) }
    private var broke: ReplayYear? { years.first { $0.isBroke } }

    private struct Point: Identifiable {
        let isPlan: Bool
        let age: Int
        let cents: Int
        var id: String { "\(isPlan)-\(age)" }
    }

    private var points: [Point] {
        let start = years.first.map { [Point(isPlan: true, age: $0.age, cents: $0.opened), Point(isPlan: false, age: $0.age, cents: $0.opened)] } ?? []
        return start + years.map { Point(isPlan: true, age: $0.age + 1, cents: $0.planned) } + lived.map { Point(isPlan: false, age: $0.age + 1, cents: max($0.closed, 0)) }
    }

    private func rate(_ value: Int?) -> String {
        value.map { ($0 > 0 ? "+" : "") + String(format: "%.1f%%", Double($0) / 100) } ?? "–"
    }

    private var notes: [Int: ChartNote] {
        Dictionary(uniqueKeysWithValues: years.map { year in
            let left = year.isBroke ? "Run out" : "\(LifeText.short(max(year.closed, 0))) left"
            return (year.age + 1, ChartNote(title: "\(left) after \(String(year.year))", detail: "Your plan expects \(LifeText.short(year.planned)) at \(year.age + 1)"))
        })
    }

    private var chart: some View {
        let points = points
        let last = max(years.last.map { $0.age + 1 } ?? lastsTo, retiresAt + 1)
        return Chart(points) { point in
            LineMark(x: .value("Age", point.age), y: .value("Savings", Double(point.cents) / 100), series: .value("Line", point.isPlan ? 0 : 1))
                .lineStyle(StrokeStyle(lineWidth: point.isPlan ? 2 : 3, lineCap: .round, lineJoin: .round))
                .foregroundStyle(point.isPlan ? Color.secondary.opacity(0.45) : Color.accentColor)
        }
        .chartOverlay { proxy in ChartHover(proxy: proxy, ages: retiresAt...last, notes: notes, select: { _ in }) }
        .chartXScale(domain: retiresAt...last)
        .chartYAxis {
            AxisMarks { value in
                AxisGridLine().foregroundStyle(Color.secondary.opacity(0.2))
                AxisValueLabel { if let dollars = value.as(Double.self) { Text(LifeText.short(Int(dollars * 100))) } }
            }
        }
        .chartXAxis {
            AxisMarks { value in
                AxisValueLabel { if let age = value.as(Int.self) { Text("Age \(age)") } }
            }
        }
        .frame(height: 200)
    }

    private func key(_ name: String, _ color: Color) -> some View {
        HStack(spacing: 7) {
            Capsule().fill(color).frame(width: 24, height: 3)
            Text(name)
        }
    }

    private func cell(_ text: String, _ value: Int?, width: CGFloat = 84) -> some View {
        Text(text).foregroundStyle((value ?? 0) < 0 ? Palette.critical : .primary).frame(width: width, alignment: .trailing)
    }

    private func heading(_ title: String, _ help: String, width: CGFloat = 84) -> some View {
        Text(title).frame(width: width, alignment: .trailing).help(help)
    }

    private var table: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 12) {
                Text("Year").frame(width: 48, alignment: .leading)
                Text("Age").frame(width: 32, alignment: .leading)
                heading("Stocks", "What US stocks really returned that year, dividends included, before inflation")
                heading("Bonds", "What ten-year Treasury bonds really returned that year, before inflation")
                heading("Inflation", "How much prices really rose that year")
                heading("You earn", "Your mix of the two, after inflation, then moved so that all 98 years average what your plan expects", width: 92)
                heading("You start with", "Your savings as the year opens", width: 100)
                heading("Market", "What that year's market did to your savings", width: 100)
                heading("In and out", "Spending, taxes and one-time costs, less Social Security, any pension and anything else coming in", width: 100)
                heading("You end with", "What's left for the next year", width: 100)
                Spacer(minLength: 0)
            }
            .font(.callout)
            .foregroundStyle(.secondary)
            .padding(.bottom, 6)
            Divider()
            ForEach(lived) { year in
                HStack(spacing: 12) {
                    Text(year.stocks == nil ? "–" : String(year.year)).frame(width: 48, alignment: .leading)
                    Text(String(year.age)).foregroundStyle(.secondary).frame(width: 32, alignment: .leading)
                    cell(rate(year.stocks), year.stocks)
                    cell(rate(year.bonds), year.bonds)
                    cell(rate(year.inflation), nil)
                    cell(rate(year.growth), year.growth, width: 92)
                    cell(Format.dollars(year.opened), year.opened, width: 100)
                    cell(Format.signedDollars(year.made), year.made, width: 100)
                    cell(Format.signedDollars(year.moved), nil, width: 100)
                    cell(Format.dollars(year.closed), year.closed, width: 100).fontWeight(.medium)
                    Spacer(minLength: 0)
                }
                .frame(height: 26)
            }
            if let broke {
                Divider()
                Text("The money has run out at \(broke.age).").foregroundStyle(Palette.critical).frame(height: 30)
            }
        }
        .monospacedDigit()
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 24) {
                key("This market", .accentColor)
                key("Your plan, growing the same every year", .secondary.opacity(0.45))
                Text("Savings in today's money").foregroundStyle(.secondary)
            }
            .font(.callout)
            chart
            table
            if lived.contains(where: { $0.stocks == nil }) {
                Text("A dash means the record has ended, so savings grow as planned from there.").font(.callout).foregroundStyle(.secondary)
            }
        }
    }
}
