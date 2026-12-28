import SwiftUI

struct BetSummary: View {
    let life: Life

    private func short(_ outcome: BetOutcome) -> String {
        guard let retiring = life.retiring else { return outcome.runsOut.map { "\($0)" } ?? "\(life.lastAge)+" }
        if let age = outcome.earliest { return "\(age)" }
        return brokeBefore(retiring, outcome).map { "Broke at \($0)" } ?? "Never retire"
    }

    private func brokeBefore(_ retiring: Decision, _ outcome: BetOutcome) -> Int? {
        outcome.runsOut.flatMap { $0 < life.start(retiring) ? $0 : nil }
    }

    private func whyNever(_ outcome: BetOutcome?) -> String? {
        guard let retiring = life.retiring, let outcome, outcome.earliest == nil else { return nil }
        return brokeBefore(retiring, outcome) == nil ? "money always runs out" : "so you never retire"
    }

    private func step(_ title: String, _ outcome: BetOutcome?, against before: BetOutcome?, hint: String) -> some View {
        let change = outcome.flatMap { now in before.map { life.change(from: $0, to: now) } } ?? ""
        let isMove = change.hasSuffix("later") || change.hasSuffix("sooner")
        let isBad = outcome.map { life.retiring != nil ? $0.earliest == nil : $0.runsOut != nil } ?? false
        return VStack(alignment: .leading, spacing: 4) {
            Text(title).foregroundStyle(.secondary)
            Text(outcome.map(short) ?? "–")
                .font(.system(size: 34, weight: .semibold))
                .foregroundStyle(outcome == nil ? Color.secondary.opacity(0.5) : isBad ? Palette.critical : .primary)
                .minimumScaleFactor(0.6)
                .frame(height: 42, alignment: .leading)
            Text(isMove ? change : whyNever(outcome) ?? (change == "no difference" ? "No difference" : outcome == nil || before == nil ? hint : ""))
                .foregroundStyle(!isMove ? .secondary : change.hasSuffix("later") ? Palette.critical : Palette.good)
        }
        .lineLimit(1)
        .frame(width: 168, alignment: .leading)
    }

    private var arrow: some View {
        Image(systemName: "arrow.right").font(.title2).foregroundStyle(.tertiary).frame(height: 42).padding(.top, 21)
    }

    private func countsOnWindfall(_ outcome: BetOutcome) -> String? {
        guard let windfall = life.ticked.first(where: { $0.bet == "windfall" }), let age = outcome.earliest, age < windfall.age else { return nil }
        return "That counts on the \(LifeText.short(life.value("good_windfall") ?? 0)) still coming at \(windfall.age)."
    }

    private var roomToSpend: String? {
        guard let retiring = life.retiring else { return nil }
        let age = life.start(retiring)
        guard let room = life.room else { return "Spending less wouldn't be enough to retire at \(age), as planned." }
        let since = life.counted.map(\.age).min() ?? life.firstAge
        let basis = life.isOn("plan_b_spend_less") || life.isOn("plan_b_spend_more") ? ", on top of the change you ticked" : ""
        if room == 0 { return "Retiring at \(age), as planned, just works." }
        return room > 0
            ? "Or still retire at \(age), as planned, and spend \(room)% more from \(since) on\(basis)."
            : "To still retire at \(age), as planned, you'd spend \(-room)% less from \(since) on\(basis)."
    }

    private var rentCostsMore: String? {
        guard let home = life.homeAhead, life.isOn("plan_b_skip_home"), life.isWorse(life.withPlanB, than: life.together), let rent = life.value("plan_b_rent") else { return nil }
        let sums = HomeSums(home, life: life)
        let owning = Int(sums.monthly) * 12 + (home.value("set:expense:Rent / owning") ?? 0)
        guard rent > owning else { return nil }
        return "Renting at \(LifeText.perMonth(rent)) a month costs more than owning at \(LifeText.perMonth(owning)), once you've paid \(LifeText.short(Int(sums.upFront))) up front. Try a lower rent."
    }

    private var last: BetOutcome { life.hasPlanB ? life.withPlanB : life.together }

    var body: some View {
        let count = life.counted.count
        return HStack(alignment: .top, spacing: 28) {
            VStack(alignment: .leading, spacing: 14) {
                HStack(alignment: .top, spacing: 14) {
                    step("Your plan", life.planned, against: nil, hint: life.retiring == nil ? "how long money lasts" : "earliest you can retire")
                    arrow
                    step(
                        count < 2 ? "If that happens" : "If all \(count) happen", count == 0 ? nil : life.together, against: life.planned,
                        hint: "tick a bet")
                    arrow
                    step("And you act", life.hasPlanB ? life.withPlanB : nil, against: life.together, hint: "tick what you'd do")
                }
                VStack(alignment: .leading, spacing: 4) {
                    if let roomToSpend {
                        Text(roomToSpend)
                            .fontWeight(.medium)
                            .help("Everything but housing, daycare, school and college, with your money still lasting to \(life.lastsTo)")
                    }
                    if let countsOn = countsOnWindfall(last) { Text(countsOn).foregroundStyle(.secondary) }
                    if let rentCostsMore { Text(rentCostsMore).foregroundStyle(.secondary) }
                }
                .fixedSize(horizontal: false, vertical: true)
            }
            .frame(width: 592, alignment: .leading)
            Divider()
            BetStory(life: life).frame(maxWidth: .infinity, alignment: .leading)
        }
        .padding(16)
        .frame(maxWidth: .infinity, minHeight: 168, alignment: .topLeading)
        .background(RoundedRectangle(cornerRadius: 10).fill(Color.secondary.opacity(0.08)))
        .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(Color.secondary.opacity(0.35)))
        .fixedSize(horizontal: false, vertical: true)
    }
}
