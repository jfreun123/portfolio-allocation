import SwiftUI

struct StoryPart: Equatable {
    let text: String
    let isChanged: Bool
}

extension [StoryPart] {
    var told: String { map(\.text).joined(separator: " · ") }
}

extension Life {
    private func isTicked(_ bets: String...) -> Bool { counted.contains { bets.contains($0.bet) } }

    private func short(_ item: String) -> String { LifeText.short(value(item) ?? 0) }
    private func percent(_ item: String) -> String { LifeText.percent(value(item) ?? 0) }

    private func ticked(_ bet: String, _ text: String) -> [StoryPart] { isTicked(bet) ? [StoryPart(text: text, isChanged: true)] : [] }

    func jobSkipped(retiringAt age: Int) -> String? {
        let shown = asTicked.first ?? self
        return shown.path.first { job in
            job.name != shown.retiring?.name && shown.start(job) == age && ((job.value("set:pay") ?? 0) > 0 || (job.value("comp") ?? 0) > 0)
        }?.name
    }

    private var skippedStory: [StoryPart] {
        let shown = asTicked.first ?? self
        guard let age = shown.retiring.map(shown.start), let job = jobSkipped(retiringAt: age) else { return [] }
        return [StoryPart(text: "No “\(job)”: you retire at \(age), just as it starts", isChanged: true)]
    }

    var workStory: [StoryPart] {
        var words = ""
        let steps = story.pay.enumerated().filter { $0.offset == 0 || $0.element.total != story.pay[$0.offset - 1].total }.map(\.element)
        for (index, pay) in steps.enumerated() {
            let next = index + 1 < steps.count ? steps[index + 1] : nil
            guard pay.total > 0 else { break }
            words += (words.isEmpty ? "You earn " : ", then ") + LifeText.short(pay.total)
            words += next.map { $0.total > 0 ? " until \($0.age)" : " until you retire" } ?? " for good"
        }
        let isPayChanged = counted.contains { BetKind($0) == .work && $0.bet != "side" }
        return [StoryPart(text: words.isEmpty ? "You don't work" : words, isChanged: isPayChanged)]
            + skippedStory
            + ticked("side", "Side business earns \(short("good_side_pay")) a year until \(value("good_side_until") ?? 0)")
    }

    var homePaidByFamily: Int? {
        guard let bet = setbacks.first(where: { $0.bet == "home_help" }), let planned = path.first(where: { $0.name == bet.decision }) else { return nil }
        let shown = asTicked.first ?? self
        let sums = HomeSums(shown.path.first { $0.name == bet.decision } ?? planned, life: shown)
        let given = Double((planned.value("asset_help") ?? 0) + (value("good_home_help") ?? 0))
        return sums.price > 0 && given >= sums.price ? Int(sums.price) : nil
    }

    private var homeHelpStory: String {
        homePaidByFamily.map { "Family pays for your \(LifeText.short($0)) home" } ?? "Family adds \(short("good_home_help")) toward your home"
    }

    private var weddingStory: [StoryPart] {
        guard let age = story.married else { return [StoryPart(text: "You don't marry", isChanged: isTicked("marry_never"))] }
        let wedding = StoryPart(text: "You marry at \(age)", isChanged: false)
        guard story.partnerPay > 0 else { return [wedding] }
        let until = story.partnerUntil.map { " until you're \($0)" } ?? ""
        return [wedding, StoryPart(text: "They earn \(LifeText.short(story.partnerPay))" + until, isChanged: isTicked("partner", "partner_more", "partner_stops"))]
    }

    var familyStory: [StoryPart] {
        let kid = story.firstKid.map { [StoryPart(text: "\(firstKid == "Your kid" ? "Kid" : "First kid") at \($0)", isChanged: false)] } ?? []
        return weddingStory + kid
            + ticked("divorce", "Divorce at \(value("bad_divorce_age") ?? 0) takes \(percent("bad_divorce_share")) of your savings")
            + ticked("college_less", "College costs \(percent("good_college")) less")
            + ticked("kids_cost", "Kids cost \(percent("bad_kids_cost")) more")
    }

    var healthStory: [StoryPart] {
        ticked("health", "Health problem at \(value("bad_health_age") ?? 0) costs \(short("bad_health_cost"))")
            + ticked("parent", "A parent's care costs \(short("bad_parent_cost")) at \(value("bad_parent_age") ?? 0)")
            + ticked("old_care", "You need care at \(value("bad_care_age") ?? 0): \(short("bad_care_cost")) a year for \(value("bad_care_years") ?? 0) years")
    }

    private var growthStory: String {
        let later = (asTicked.first ?? self).growthOnceRetired.map { " until you retire, then \(LifeText.percent($0))" } ?? ""
        return "Investments grow \(LifeText.percent(story.growth))" + later
    }

    var moneyStory: [StoryPart] {
        [
            StoryPart(text: growthStory, isChanged: isTicked("growth", "growth_more")),
            StoryPart(text: "Inflation is \(LifeText.percent(story.raise))", isChanged: isTicked("inflation", "inflation_less")),
        ]
            + ticked("flat", "No growth for the first \(value("bad_flat_years") ?? 0) years")
            + ticked("creep", "Spending creeps up \(percent("bad_creep"))")
            + ticked("creep_less", value("good_creep") == 0 ? "Spending doesn't creep up" : "Spending creeps up \(percent("good_creep"))")
            + ticked("home_cost", "Your home costs \(percent("bad_home_cost")) more")
            + ticked("home_help", homeHelpStory)
            + ticked("windfall", "You come into \(short("good_windfall")) at \(value("good_windfall_age") ?? 0)")
            + ticked("crash", "The market falls \(percent("crash")) the year you stop")
            + ticked("benefits", "No Social Security")
    }
}

struct BetStory: View {
    let life: Life

    private func text(_ parts: [StoryPart]) -> Text {
        parts.enumerated().reduce(Text("")) { told, part in
            let gap = part.offset == 0 ? Text("") : Text("  ·  ").foregroundStyle(.tertiary)
            let words = Text(part.element.text)
                .fontWeight(part.element.isChanged ? .medium : .regular)
                .foregroundStyle(part.element.isChanged ? .primary : .secondary)
            return told + gap + words
        }
    }

    private func line(_ kind: BetKind, _ parts: [StoryPart]) -> some View {
        HStack(alignment: .firstTextBaseline, spacing: 8) {
            Image(systemName: kind.icon).foregroundStyle(kind.color).frame(width: 20)
            text(parts).lineSpacing(3).fixedSize(horizontal: false, vertical: true)
        }
    }

    private var lines: some View {
        VStack(alignment: .leading, spacing: 10) {
            line(.work, life.workStory)
            line(.family, life.familyStory)
            line(.health, life.healthStory.isEmpty ? [StoryPart(text: "No major health problems", isChanged: false)] : life.healthStory)
            line(.money, life.moneyStory)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }

    var body: some View {
        ViewThatFits(in: .vertical) {
            lines
            lines.font(.callout)
            ScrollView { lines.font(.callout) }
        }
        .help("What happens in your plan with everything you ticked. The bright parts are what you changed")
    }
}
