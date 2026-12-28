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

    private var trims: [SavingTip] { SavingTips.trims(life, years: goal.months / 12) }
    private var monthly: Int { Int(Double(goal.saved - goal.intoRetirement) / goal.months) }

    private var tips: [SavingTip] {
        var found: [SavingTip] = []
        if monthly > 0 {
            found.append(SavingTip(title: "Move \(Format.dollars(monthly)) a month on payday", about: "by itself, so you spend what's left. Your 401(k) is on top", adds: 0))
        }
        if let room = SavingTips.roomInRetirement(life) {
            found.append(SavingTip(title: "Put more in your 401(k)", about: "\(LifeText.short(room)) a year of room left, and it lowers your tax", adds: 0))
        }
        return found + trims
    }

    private func line(_ tip: SavingTip) -> some View {
        VStack(spacing: 0) {
            Divider()
            HStack(spacing: 12) {
                VStack(alignment: .leading, spacing: 2) {
                    Text(tip.title)
                    Text(tip.about).font(.callout).foregroundStyle(.secondary)
                }
                Spacer(minLength: 0)
                Text(tip.adds > 0 ? "+\(Format.dollars(tip.adds))" : "").fontWeight(.medium).foregroundStyle(Palette.good)
            }
            .lineLimit(1)
            .frame(height: 52)
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline, spacing: 12) {
                Text("How to get there").font(.title2).fontWeight(.semibold)
                if !trims.isEmpty {
                    Text("The cuts are extra. All of them would bring you to \(LifeText.short(goal.total + trims.map(\.adds).reduce(0, +))) by \(goal.day).").foregroundStyle(.secondary)
                }
            }
            TwoColumns(items: tips, minWidth: 560, rowSpacing: 0, row: line).font(.title3)
        }
        .padding(.top, 8)
    }
}
