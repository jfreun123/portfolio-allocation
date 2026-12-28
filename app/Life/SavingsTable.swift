import SwiftUI

struct SavingsTable: View, Equatable {
    let years: [LifeYear]
    let starts: [Int: String]
    let dollars: Dollars
    private static let notes: CGFloat = 310

    static func == (left: SavingsTable, right: SavingsTable) -> Bool {
        left.dollars == right.dollars && left.starts == right.starts && left.years == right.years
    }

    private struct Line: Identifiable {
        let id: Int
        let pay: Int
        let partner: Int
        let housing: Int
        let other: Int
        let investments: Int
        let retirement: Int
        let savings: Int
        let home: Int
        var total: Int { investments + retirement }
    }

    private var lines: [Line] {
        years.map { year in
            let price = { dollars.of($0, year.priceLevel) }
            return Line(
                id: year.age, pay: price(year.payToday - year.partnerToday), partner: price(year.partnerToday), housing: price(year.housingToday),
                other: price(year.costsToday - year.housingToday), investments: price(year.investedToday - year.contributedToday),
                retirement: price(year.contributedToday), savings: year.savings(in: dollars), home: price(year.assetsToday))
        }
    }

    private func amount(_ cents: Int) -> some View {
        Text(cents == 0 ? "–" : Format.dollars(cents))
            .foregroundStyle(cents < 0 ? Palette.critical : cents == 0 ? .secondary : .primary)
            .frame(minWidth: 76, maxWidth: .infinity, alignment: .trailing)
    }

    private func heading(_ title: String, _ help: String) -> some View {
        Text(title).frame(minWidth: 76, maxWidth: .infinity, alignment: .trailing).help(help)
    }

    var body: some View {
        let shown = lines
        let hasPartner = shown.contains { $0.partner != 0 }
        let ownsHome = shown.contains { $0.home != 0 }
        return VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 12) {
                Text("Age").frame(width: 50, alignment: .leading)
                heading(hasPartner ? "Your pay" : "Take-home", "After tax and your 401(k), with any benefits or extra income" + (hasPartner ? ". Tax saved by filing together is in here" : ""))
                if hasPartner { heading("Partner's pay", "What they'd take home on their own, after tax and their 401(k), and their Social Security") }
                heading("Housing", "Rent, or the mortgage plus taxes and fees. A down payment isn't included: it comes out of savings")
                heading("Other costs", hasPartner ? "Everything else the two of you spend. It creeps up a little each year while you work, then stays level once you retire" : "Everything else you spend. It creeps up a little each year while you work, then stays level once you retire")
                heading("Investments", "Take-home pay less housing and other costs, emergency fund included. Below zero, it comes out of your savings")
                heading("401(k)", "What you and your company put in")
                heading("Added", "Added to savings this year: investments and 401(k) together")
                heading("Savings", "All your investments, 401(k) and cash at the start of the year. A home is separate")
                if ownsHome { heading("Home", "What the home is worth, less anything owed on it") }
                Text("What changes").padding(.leading, 20).frame(width: SavingsTable.notes, alignment: .leading)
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
                    if hasPartner { amount(line.partner) }
                    amount(line.housing)
                    amount(line.other)
                    amount(line.investments)
                    amount(line.retirement)
                    amount(line.total).fontWeight(.medium)
                    amount(line.savings)
                    if ownsHome { amount(line.home) }
                    Text(starts[line.id] ?? "").foregroundStyle(.secondary).lineLimit(2).font(.callout).padding(.leading, 20).frame(width: SavingsTable.notes, alignment: .leading)
                        .help(starts[line.id] ?? "")
                }
                .frame(height: 32)
            } }
            .frame(height: CGFloat(shown.count) * 32)
            Divider()
            HStack(spacing: 12) {
                Text("Total").frame(width: 50, alignment: .leading)
                amount(shown.reduce(0) { $0 + $1.pay })
                if hasPartner { amount(shown.reduce(0) { $0 + $1.partner }) }
                amount(shown.reduce(0) { $0 + $1.housing })
                amount(shown.reduce(0) { $0 + $1.other })
                amount(shown.reduce(0) { $0 + $1.investments })
                amount(shown.reduce(0) { $0 + $1.retirement })
                amount(shown.reduce(0) { $0 + $1.total })
                Text("").frame(maxWidth: .infinity)
                if ownsHome { Text("").frame(maxWidth: .infinity) }
                Color.clear.frame(width: SavingsTable.notes, height: 1)
            }
            .fontWeight(.semibold)
            .frame(height: 32)
        }
        .monospacedDigit()
    }
}
