import SwiftUI

struct SavingsTable: View, Equatable {
    let years: [LifeYear]
    let inTodaysDollars: Bool
    let starts: [Int: String]

    static func == (left: SavingsTable, right: SavingsTable) -> Bool {
        left.inTodaysDollars == right.inTodaysDollars && left.starts == right.starts && left.years == right.years
    }

    private struct Line: Identifiable {
        let id: Int
        let pay: Int
        let housing: Int
        let other: Int
        let investments: Int
        let retirement: Int
        let worth: Int
        var total: Int { investments + retirement }
    }

    private func then(_ cents: Int, _ year: LifeYear) -> Int {
        inTodaysDollars ? cents : Int((Double(cents) * Double(year.priceLevel) / 1_000_000).rounded())
    }

    private var lines: [Line] {
        years.map { year in
            let retirement = inTodaysDollars ? year.contributedToday : year.contributed
            let all = inTodaysDollars ? year.investedToday : year.invested
            return Line(
                id: year.age, pay: then(year.payToday, year), housing: then(year.housingToday, year),
                other: then(year.costsToday - year.housingToday, year), investments: all - retirement, retirement: retirement,
                worth: inTodaysDollars ? year.netWorthToday : year.netWorth)
        }
    }

    private func amount(_ cents: Int) -> some View {
        Text(cents == 0 ? "–" : Format.dollars(cents))
            .foregroundStyle(cents < 0 ? Palette.critical : cents == 0 ? .secondary : .primary)
            .frame(width: 104, alignment: .trailing)
    }

    private func heading(_ title: String, _ help: String) -> some View {
        Text(title).frame(width: 104, alignment: .trailing).help(help)
    }

    var body: some View {
        let shown = lines
        return VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                Text("Year by year").font(.title2).fontWeight(.semibold)
                Text(inTodaysDollars ? "in today's dollars" : "in future dollars").foregroundStyle(.secondary)
            }
            HStack(spacing: 12) {
                Text("Age").frame(width: 50, alignment: .leading)
                heading("Take-home", "Pay after tax and your 401(k), with any benefits or extra income")
                heading("Housing", "Rent, or the mortgage plus taxes and fees. A down payment isn't included: it comes out of net worth")
                heading("Other costs", "Everything else you spend")
                heading("Investments", "Take-home pay less housing and other costs, emergency fund included. Below zero, it comes out of your savings")
                heading("401(k)", "What you and your company put in")
                heading("Total saved", "Investments and 401(k) together")
                heading("Net worth", "At the start of the year")
                Text("What changes").padding(.leading, 20)
                Spacer(minLength: 0)
            }
            .font(.callout)
            .foregroundStyle(.secondary)
            .padding(.top, 12)
            .padding(.bottom, 6)
            Divider()
            LazyVStack(spacing: 0) { ForEach(shown) { line in
                HStack(spacing: 12) {
                    Text(String(line.id)).frame(width: 50, alignment: .leading)
                    amount(line.pay)
                    amount(line.housing)
                    amount(line.other)
                    amount(line.investments)
                    amount(line.retirement)
                    amount(line.total).fontWeight(.medium)
                    amount(line.worth).foregroundStyle(.secondary)
                    Text(starts[line.id] ?? "").foregroundStyle(.secondary).lineLimit(1).padding(.leading, 20)
                    Spacer(minLength: 0)
                }
                .frame(height: 26)
            } }
            .frame(height: CGFloat(shown.count) * 26)
            Divider()
            HStack(spacing: 12) {
                Text("Total").frame(width: 50, alignment: .leading)
                amount(shown.reduce(0) { $0 + $1.pay })
                amount(shown.reduce(0) { $0 + $1.housing })
                amount(shown.reduce(0) { $0 + $1.other })
                amount(shown.reduce(0) { $0 + $1.investments })
                amount(shown.reduce(0) { $0 + $1.retirement })
                amount(shown.reduce(0) { $0 + $1.total })
                Spacer(minLength: 0)
            }
            .fontWeight(.semibold)
            .frame(height: 32)
        }
        .monospacedDigit()
    }
}
