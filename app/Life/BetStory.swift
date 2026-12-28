import SwiftUI

extension Life {
    private func isTicked(_ bet: String) -> Bool { counted.contains { $0.bet == bet } }

    var workStory: String {
        var words = ""
        let steps = story.pay.enumerated().filter { $0.offset == 0 || $0.element.total != story.pay[$0.offset - 1].total }.map(\.element)
        for (index, pay) in steps.enumerated() {
            let next = index + 1 < steps.count ? steps[index + 1] : nil
            guard pay.total > 0 else { break }
            words += (words.isEmpty ? "You earn " : ", then ") + LifeText.short(pay.total)
            words += next.map { $0.total > 0 ? " until \($0.age)" : " until you retire" } ?? " for good"
        }
        let side = isTicked("side") ? ". A side business brings \(LifeText.short(value("good_side_pay") ?? 0)) a year until \(value("good_side_until") ?? 0)" : ""
        return (words.isEmpty ? "You don't work" : words) + side
    }

    var homePaidByFamily: Int? {
        guard let bet = setbacks.first(where: { $0.bet == "home_help" }), let planned = path.first(where: { $0.name == bet.decision }) else { return nil }
        let shown = asTicked.first ?? self
        let sums = HomeSums(shown.path.first { $0.name == bet.decision } ?? planned, life: shown)
        let given = Double((planned.value("asset_help") ?? 0) + (value("good_home_help") ?? 0))
        return sums.price > 0 && given >= sums.price ? Int(sums.price) : nil
    }

    private var homeHelpStory: String {
        homePaidByFamily.map { "Family pays for all \(LifeText.short($0)) of your home" } ?? "Family adds \(LifeText.short(value("good_home_help") ?? 0)) toward your home"
    }

    var familyStory: String {
        var parts: [String] = []
        if let age = story.married {
            let earns = story.partnerPay > 0 ? ", and your partner earns \(LifeText.short(story.partnerPay))" + (story.partnerUntil.map { " until \($0)" } ?? "") : ""
            parts.append("You marry at \(age)" + earns)
        } else {
            parts.append("You don't marry")
        }
        if let age = story.firstKid { parts.append("\(firstKid) comes at \(age)") }
        if isTicked("divorce") { parts.append("You divorce at \(value("bad_divorce_age") ?? 0) and lose \(LifeText.percent(value("bad_divorce_share") ?? 0)) of your savings") }
        if isTicked("college_less") { parts.append("College costs \(LifeText.percent(value("good_college") ?? 0)) less") }
        if isTicked("kids_cost") { parts.append("Kids cost \(LifeText.percent(value("bad_kids_cost") ?? 0)) more") }
        return parts.joined(separator: ". ")
    }

    var healthStory: String? {
        var parts: [String] = []
        if isTicked("health") { parts.append("A health problem at \(value("bad_health_age") ?? 0) costs you \(LifeText.short(value("bad_health_cost") ?? 0))") }
        if isTicked("parent") { parts.append("A parent's care costs you \(LifeText.short(value("bad_parent_cost") ?? 0)) at \(value("bad_parent_age") ?? 0)") }
        if isTicked("old_care") {
            parts.append("You need care from \(value("bad_care_age") ?? 0) for \(value("bad_care_years") ?? 0) years, at \(LifeText.short(value("bad_care_cost") ?? 0)) a year")
        }
        return parts.isEmpty ? nil : parts.joined(separator: ". ")
    }

    var moneyStory: String {
        var parts = ["Investments grow \(LifeText.percent(story.growth)) a year, and inflation is \(LifeText.percent(story.raise))"]
        if isTicked("flat") { parts.append("The first \(value("bad_flat_years") ?? 0) years bring no growth") }
        if isTicked("creep") { parts.append("Your spending creeps up \(LifeText.percent(value("bad_creep") ?? 0)) a year") }
        if isTicked("creep_less") { parts.append("Your spending creeps up \(LifeText.percent(value("good_creep") ?? 0)) a year") }
        if isTicked("home_cost") { parts.append("Your home costs \(LifeText.percent(value("bad_home_cost") ?? 0)) more") }
        if isTicked("home_help") { parts.append(homeHelpStory) }
        if isTicked("windfall") { parts.append("You come into \(LifeText.short(value("good_windfall") ?? 0)) at \(value("good_windfall_age") ?? 0)") }
        if isTicked("crash") { parts.append("The market falls \(LifeText.percent(value("crash") ?? 0)) the year you stop working") }
        if isTicked("benefits") { parts.append("Social Security pays nothing") }
        return parts.joined(separator: ". ")
    }
}

struct BetStory: View {
    let life: Life

    private func line(_ kind: BetKind, _ text: String) -> some View {
        let isChanged = life.counted.contains { BetKind($0) == kind }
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
