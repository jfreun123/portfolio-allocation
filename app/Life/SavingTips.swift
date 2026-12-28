import SwiftUI

struct SavingTip: Identifiable {
    let title: String
    let about: String
    let adds: Int
    var id: String { title }
}

enum SavingTips {
    static let flexible = ["Dining out", "Shopping", "Vacation", "Activities", "Gym", "Clothes", "Subscriptions", "Gifts", "Personal care", "Transportation"]
    static let cut = 0.2
    static let most = 3
    static let retirementLimit = 2_450_000
    static let leastRoom = 100_000

    static func trims(_ life: Life, years: Double) -> [SavingTip] {
        let costs = flexible.map { (name: $0, yearly: life.value("expense:\($0)") ?? 0) }.filter { $0.yearly > 0 }
        return costs.sorted { $0.yearly > $1.yearly }.prefix(most).map { cost in
            let less = Int(Double(cost.yearly) * (1 - cut))
            return SavingTip(
                title: "\(cost.name): a fifth less",
                about: "\(LifeText.perMonth(cost.yearly)) a month now, \(LifeText.perMonth(less)) instead",
                adds: Int(Double(cost.yearly - less) * years))
        }
    }

    static func roomInRetirement(_ life: Life) -> Int? {
        let own = Double(life.pay.total) * Double(life.value("own_401k") ?? 0) / 10_000
        let room = retirementLimit - Int(own)
        return life.pay.total > 0 && room >= leastRoom ? room : nil
    }
}

struct SavingTipsPart: View {
    let life: Life
    let goal: Goal
    let months: Double
    let day: String

    private var trims: [SavingTip] { SavingTips.trims(life, years: months / 12) }
    private var monthly: Int { Int(Double(goal.saved - goal.intoRetirement) / months) }

    private func line(_ title: String, _ about: String, _ amount: String = "") -> some View {
        GridRow {
            VStack(alignment: .leading, spacing: 2) {
                Text(title)
                Text(about).font(.callout).foregroundStyle(.secondary)
            }
            .gridColumnAlignment(.leading)
            Text(amount).fontWeight(.medium).foregroundStyle(Palette.good)
        }
        .frame(height: 52)
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("How to get there").font(.title2).fontWeight(.semibold)
            Grid(alignment: .trailing, horizontalSpacing: 48, verticalSpacing: 0) {
                if monthly > 0 {
                    line("Move \(Format.dollars(monthly)) a month on payday", "set it up to go by itself, so you spend what's left. Your 401(k) is on top")
                    Divider()
                }
                if let room = SavingTips.roomInRetirement(life) {
                    line("Put more in your 401(k)", "you have \(LifeText.short(room)) a year of room left, and it lowers your tax")
                    Divider()
                }
                ForEach(trims) { tip in
                    line(tip.title, tip.about, "+\(Format.dollars(tip.adds))")
                    Divider()
                }
            }
            .font(.title3)
            .fixedSize()
            if !trims.isEmpty {
                Text("Those cuts are extra, on top of the goal. All of them together would bring you to \(LifeText.short(goal.total + trims.map(\.adds).reduce(0, +))) by \(day).")
            }
        }
        .padding(.top, 14)
    }
}
