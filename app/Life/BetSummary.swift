import SwiftUI

struct BetSummary: View {
    let life: Life
    private static let storyHeight: CGFloat = 190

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
            Text(isMove ? change : whyNever(outcome) ?? (change == "no difference" ? "No difference" : outcome == nil || before == nil ? hint : life.retiring == nil ? "" : "earliest you can retire"))
                .foregroundStyle(!isMove ? .secondary : change.hasSuffix("later") ? Palette.critical : Palette.good)
        }
        .lineLimit(1)
        .frame(width: 168, alignment: .leading)
    }

    private func happening(_ count: Int, _ response: String) -> String {
        count == 1 ? "It happens, \(response)" : "\(count == 2 ? "Both" : "All \(count)"), and \(response)"
    }

    private var arrow: some View {
        Image(systemName: "arrow.right").font(.title2).foregroundStyle(.tertiary).frame(height: 42).padding(.top, 21)
    }

    private func countsOnWindfall(_ outcome: BetOutcome) -> String? {
        guard let windfall = life.ticked.first(where: { $0.bet == "windfall" }), let age = outcome.earliest, age < windfall.age else { return nil }
        return "That counts on the \(LifeText.short(life.value("good_windfall") ?? 0)) still coming at \(windfall.age)."
    }

    @ViewBuilder private var asPlanned: some View {
        if let retiring = life.retiring {
            let shown = life.asTicked.first ?? life
            let age = shown.retiring.map(shown.start) ?? life.start(retiring)
            let isMoved = age != life.start(retiring)
            let since = life.counted.map(\.age).min() ?? life.firstAge
            HStack(spacing: 8) {
                Image(systemName: "flag.fill").foregroundStyle(.secondary).frame(width: 16)
                Text(isMoved ? "To retire at \(age)" : "To still retire at \(age)").foregroundStyle(.secondary)
                Text(life.spendingThatFits).fontWeight(.semibold)
                    .foregroundStyle((life.spendingRoom ?? -1) < 0 ? Palette.critical : (life.spendingRoom ?? 0) > 0 ? Palette.good : .primary)
            }
            .help("Next to what your plan spends, from \(since) on, on everything but housing, daycare, school and college. Your money still lasts to \(life.lastsTo)")
        }
    }

    private var rentCostsMore: String? {
        guard let home = life.homeAhead, life.isOn("plan_b_skip_home"), life.isWorse(life.withPlanB, than: life.together), let rent = life.value("plan_b_rent") else { return nil }
        let sums = HomeSums(home, life: life)
        let owning = Int(sums.monthly) * 12 + (home.value("set:expense:Rent / owning") ?? 0)
        guard rent > owning else { return nil }
        return "Renting at \(LifeText.perMonth(rent)) a month costs more than owning at \(LifeText.perMonth(owning)), once you've paid \(LifeText.short(Int(sums.upFront))) up front. Try a lower rent."
    }

    private var notes: String { [countsOnWindfall(last), rentCostsMore].compactMap { $0 }.joined(separator: " ") }

    private var last: BetOutcome { life.hasPlanB ? life.withPlanB : life.together }

    var body: some View {
        let count = life.counted.count
        return VStack(alignment: .leading, spacing: 16) {
            HStack(alignment: .top, spacing: 28) {
                VStack(alignment: .leading, spacing: 14) {
                    HStack(alignment: .top, spacing: 14) {
                        step("Your plan", life.planned, against: nil, hint: life.retiring == nil ? "how long money lasts" : "earliest you can retire")
                        arrow
                        step(
                            count == 0 ? "If a bet happens" : happening(count, "you do nothing"), count == 0 ? nil : life.together, against: life.planned,
                            hint: "tick a bet")
                        arrow
                        step(count == 0 ? "If you act" : happening(count, "you act"), life.hasPlanB ? life.withPlanB : nil, against: life.together, hint: "tick what you'd do")
                    }
                    Divider()
                    VStack(alignment: .leading, spacing: 4) {
                        asPlanned
                        Text(notes).foregroundStyle(.secondary).lineLimit(2).minimumScaleFactor(0.7).help(notes)
                    }
                }
                .frame(width: 592, alignment: .leading)
                Divider()
                BetStory(life: life).frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
            }
            .frame(height: BetSummary.storyHeight, alignment: .top)
            Divider()
            WorthPart(life: life)
        }
        .padding(16)
        .frame(maxWidth: .infinity, minHeight: 168, alignment: .topLeading)
        .background(RoundedRectangle(cornerRadius: 10).fill(Color.secondary.opacity(0.08)))
        .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(Color.secondary.opacity(0.35)))
        .fixedSize(horizontal: false, vertical: true)
    }
}

extension Life {
    private static let mostRoom = 300

    var spendingRoom: Int? {
        guard let room else { return nil }
        let less = isOn("plan_b_spend_less") ? 1 - Double(value("plan_b_spending") ?? 0) / 10_000 : 1
        let more = isOn("plan_b_spend_more") ? 1 + Double(value("plan_b_spending_more") ?? 0) / 10_000 : 1
        return Int(((less * more * (1 + Double(room) / 100) - 1) * 100).rounded())
    }

    var spendingThatFits: String {
        guard let room = spendingRoom else { return "no spending cut is enough" }
        if self.room == Life.mostRoom { return "you can spend far more than planned" }
        return room == 0 ? "spend what you planned" : room > 0 ? "you can spend \(room)% more than planned" : "spend \(-room)% less than planned"
    }
}
