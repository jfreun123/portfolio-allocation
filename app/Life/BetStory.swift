import SwiftUI

extension Life {
    private func isTicked(_ bet: String) -> Bool { ticked.contains { $0.bet == bet } }

    var workStory: String {
        var words = ""
        for (index, pay) in story.pay.enumerated() {
            let next = index + 1 < story.pay.count ? story.pay[index + 1] : nil
            guard pay.total > 0 else { break }
            words += (words.isEmpty ? "You earn " : ", then ") + LifeText.short(pay.total)
            words += next.map { $0.total > 0 ? " until \($0.age)" : " until you retire" } ?? " for good"
        }
        return words.isEmpty ? "You don't work" : words
    }

    var familyStory: String {
        var parts: [String] = []
        if let age = story.married {
            let earns = story.partnerPay > 0 ? ", and your partner earns \(LifeText.short(story.partnerPay))" + (story.partnerUntil.map { " until \($0)" } ?? "") : ""
            parts.append("You marry at \(age)" + earns)
        } else {
            parts.append("You don't marry")
        }
        if let age = story.firstKid { parts.append("Your first kid comes at \(age)") }
        if isTicked("kids_cost") { parts.append("Daycare, school and college cost \(LifeText.percent(value("bad_kids_cost") ?? 0)) more") }
        return parts.joined(separator: ". ")
    }

    var healthStory: String? {
        guard isTicked("health") else { return nil }
        return "A health problem at \(value("bad_health_age") ?? 0) costs you \(LifeText.short(value("bad_health_cost") ?? 0))"
    }

    var moneyStory: String {
        var parts = ["Investments grow \(LifeText.percent(story.growth)) a year, and inflation is \(LifeText.percent(story.raise))"]
        if isTicked("windfall") { parts.append("You come into \(LifeText.short(value("good_windfall") ?? 0)) at \(value("good_windfall_age") ?? 0)") }
        if isTicked("crash") { parts.append("The market falls \(LifeText.percent(value("crash") ?? 0)) the year you stop working") }
        if isTicked("benefits") { parts.append("Social Security pays nothing") }
        return parts.joined(separator: ". ")
    }
}

struct BetStory: View {
    let life: Life

    private func line(_ kind: BetKind, _ text: String) -> some View {
        let isChanged = life.ticked.contains { BetKind($0) == kind }
        return HStack(alignment: .firstTextBaseline, spacing: 8) {
            Image(systemName: kind.icon).foregroundStyle(kind.color).frame(width: 20)
            Text(text + ".")
                .fontWeight(isChanged ? .medium : .regular)
                .foregroundStyle(isChanged ? .primary : .secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            line(.work, life.workStory)
            line(.family, life.familyStory)
            if let health = life.healthStory { line(.health, health) }
            line(.money, life.moneyStory)
        }
        .help("What happens in your plan with everything you ticked. The bold parts are what you changed")
    }
}
