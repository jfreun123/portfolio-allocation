import SwiftUI

enum Dollars: String, CaseIterable {
    case today = "Today's dollars"
    case actual = "Actual dollars"

    var phrase: String { self == .today ? "in today's dollars" : "in the actual dollars of each year" }

    func of(_ today: Int, _ priceLevel: Int) -> Int {
        self == .today ? today : Int((Double(today) * Double(priceLevel) / 1_000_000).rounded())
    }
}

struct DollarsPicker: View {
    let inflation: Int
    @Binding var dollars: Dollars

    var body: some View {
        Picker("Dollars", selection: $dollars) {
            ForEach(Dollars.allCases, id: \.self) { Text($0.rawValue).tag($0) }
        }
        .pickerStyle(.segmented)
        .labelsHidden()
        .fixedSize()
        .help(
            "Actual dollars are what you'd see on your bank statement that year, with prices up \(LifeText.percent(inflation)) a year. "
                + "Today's dollars take that back out, so you can compare with now. Hover over a cost in any budget to see how it got there")
    }
}

extension Stage {
    func priced(in dollars: Dollars, _ level: Int) -> Stage {
        let scale = { (lines: [BudgetLine]) in lines.map { BudgetLine(item: $0.item, amount: dollars.of($0.amount, level), source: $0.source) } }
        return Stage(
            firstAge: firstAge, lastAge: lastAge, ownPay: dollars.of(ownPay, level), partnerPay: dollars.of(partnerPay, level),
            contributed: dollars.of(contributed, level), budget: scale(budget), income: scale(income))
    }
}

extension LifeYear {
    func savings(in dollars: Dollars) -> Int { dollars == .today ? netWorthToday : netWorth }
}

extension Life {
    func priceLevel(at age: Int) -> Int { steps.last?.years.first { $0.age == age }?.priceLevel ?? 1_000_000 }

    func stages(in dollars: Dollars) -> [Stage] {
        stages.map { $0.priced(in: dollars, priceLevel(at: $0.firstAge)) }
    }

    func math(_ item: String, _ now: Int, _ source: String, at age: Int) -> String {
        let setter = decisions.first { $0.name == source }
        let given = source.isEmpty ? value(item) : setter?.value("set:" + item)
        let since = setter.map(start) ?? firstAge
        var steps: [String] = []
        if let given, LifeItem.isExpense(item) {
            steps.append("\(LifeText.perMonth(given)) a month, set at \(since) by \(setter?.name ?? "What I do now")")
            if abs(now - given) >= 600 {
                steps.append("\(LifeText.perMonth(now)) a month at \(age), after \(LifeText.percent(value("creep") ?? 0)) a year of lifestyle creep while you work")
            }
        } else {
            steps.append("\(LifeText.perMonth(now)) a month at \(age), in today's dollars")
        }
        if age > firstAge {
            let actual = Dollars.actual.of(now, priceLevel(at: age))
            steps.append("\(LifeText.perMonth(actual)) a month in actual dollars, after \(LifeText.percent(inflation)) a year of inflation since \(firstAge)")
        }
        return steps.joined(separator: "\n")
    }
}
