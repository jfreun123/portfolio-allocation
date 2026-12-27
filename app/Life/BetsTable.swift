import SwiftUI

struct BetMark: View {
    let kind: BetKind

    var body: some View {
        Text("BET")
            .font(.caption2)
            .fontWeight(.bold)
            .foregroundStyle(.primary)
            .padding(.horizontal, 6)
            .padding(.vertical, 2)
            .background(Capsule().fill(kind.color.opacity(0.35)))
            .fixedSize()
            .help("A bet: mostly out of your control. “What could change it” shows what happens if it goes worse or better")
    }
}

extension Life {
    func isOn(_ item: String) -> Bool { (value(item) ?? 0) != 0 }

    var planned: BetOutcome { BetOutcome(runsOut: steps.last?.runsOut, earliest: retiring?.earliest) }

    var ticked: [Setback] { setbacks.filter(\.isTicked) }

    var counted: [Setback] { ticked.filter { !$0.isMoot } }

    func ticking(_ choice: Tickable) -> [(item: String, value: String)] {
        let swapped = !isOn(choice.item) && !choice.opposite.isEmpty && isOn(choice.opposite)
        return [(choice.item, isOn(choice.item) ? "" : "1")] + (swapped ? [(choice.opposite, "")] : [])
    }

    func label(item: String) -> String {
        setbacks.first { $0.item == item }.map(label) ?? fixLabels.first { $0.item == item }?.text ?? item
    }

    func whyMoot(_ choice: Tickable) -> String? {
        guard choice.isMoot else { return nil }
        guard !choice.blockedBy.isEmpty else { return "same as your plan" }
        let isAboutHome = ["plan_b_early_home", "plan_b_wait_home", "plan_b_cheaper_home", "plan_b_skip_home"].contains(choice.item)
        if isAboutHome, !choice.blockedBy.hasPrefix("plan_b_") { return "you'd own it by then" }
        let reason = label(item: choice.blockedBy)
        return "not if " + (reason.hasPrefix("AI") ? reason : reason.prefix(1).lowercased() + reason.dropFirst())
    }

    func answer(_ outcome: BetOutcome) -> String {
        guard retiring != nil else { return outcome.runsOut.map { "Your money runs out at \($0)" } ?? "Your money lasts to \(lastAge)" }
        return outcome.earliest.map { "You can retire at \($0)" } ?? "You could never retire"
    }

    func change(from before: BetOutcome, to after: BetOutcome) -> String {
        guard retiring != nil else {
            return before.runsOut == after.runsOut ? "no difference" : after.runsOut.map { "money runs out at \($0)" } ?? "money lasts"
        }
        if after.earliest == nil, before.earliest != nil, let broke = after.runsOut, let retiring, broke < start(retiring) { return "broke at \(broke)" }
        guard let age = after.earliest else { return before.earliest != nil ? "never" : before.runsOut == after.runsOut ? "no difference" : "still never" }
        guard let planned = before.earliest else { return "at \(age)" }
        let years = abs(age - planned)
        return years == 0 ? "no difference" : "\(years) \(years == 1 ? "year" : "years") \(age > planned ? "later" : "sooner")"
    }

    func ranked(isGood: Bool) -> [String] {
        let weight = { (outcome: BetOutcome) -> Int in
            let ages = self.retiring != nil ? (outcome.earliest, self.planned.earliest) : (outcome.runsOut, self.planned.runsOut)
            return abs((ages.0 ?? 200) - (ages.1 ?? 200))
        }
        return setbacks.filter { $0.isGood == isGood }.enumerated()
            .sorted { (weight($0.element.alone), -$0.offset) > (weight($1.element.alone), -$1.offset) }
            .map(\.element.bet)
    }

    func isWorse(_ after: BetOutcome, than before: BetOutcome) -> Bool {
        retiring != nil ? (after.earliest ?? .max) > (before.earliest ?? .max) : (after.runsOut ?? .max) < (before.runsOut ?? .max)
    }
}

struct TickRow<Label: View>: View {
    let isTicked: Bool
    let color: Color
    let effect: String
    let effectColor: Color
    var whyMoot: String?
    let toggle: () -> Void
    @ViewBuilder let label: Label

    private func tick() {
        NSApp?.keyWindow?.makeFirstResponder(nil)
        if whyMoot == nil || isTicked { toggle() }
    }

    var body: some View {
        HStack(spacing: 8) {
            Button(action: tick) {
                Image(systemName: isTicked ? "checkmark.square.fill" : "square")
                    .font(.title3)
                    .foregroundStyle(isTicked && whyMoot == nil ? color : .secondary)
                    .opacity(whyMoot == nil ? 1 : 0.5)
            }
            .buttonStyle(.plain)
            .accessibilityAddTraits(isTicked ? .isSelected : [])
            HStack(spacing: 6) { label }.opacity(whyMoot == nil ? 1 : 0.4)
            Spacer(minLength: 8)
            Text(whyMoot ?? effect).foregroundStyle(whyMoot == nil ? effectColor : .secondary)
        }
        .lineLimit(1)
        .frame(height: 32)
        .padding(.horizontal, 8)
        .background(RoundedRectangle(cornerRadius: 6).fill(!isTicked ? .clear : whyMoot == nil ? color.opacity(0.14) : Color.secondary.opacity(0.08)))
        .contentShape(Rectangle())
        .onTapGesture(perform: tick)
    }
}

struct BetsTable: View {
    let life: Life
    let store: Store
    @AppStorage("showsAllWrong") private var showsAllWrong = false
    @AppStorage("showsAllRight") private var showsAllRight = false
    @State private var wrongRanked: [String]
    @State private var rightRanked: [String]

    private static let mostWrong = 11
    private static let mostRight = 4

    init(life: Life, store: Store) {
        self.life = life
        self.store = store
        _wrongRanked = State(initialValue: life.ranked(isGood: false))
        _rightRanked = State(initialValue: life.ranked(isGood: true))
    }

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat = 66) -> some View {
        AmountField(entry: life.entry(item), unit: unit, width: width) { store.setLife("base", "", item, $0) }
    }

    private func job(_ name: String) -> String {
        let pay = life.path.first { $0.name == name }?.pay?.total
        return pay.map { "The \(LifeText.short($0)) job" } ?? name
    }

    private func pay(_ setback: Setback, percent: Int) -> some View {
        let planned = life.path.first { $0.name == setback.decision }?.pay?.total ?? 0
        return Text("so \(LifeText.short(planned / 10_000 * percent))").foregroundStyle(.secondary)
    }

    private func age(_ age: Int) -> some View { Text("at \(age)").foregroundStyle(.secondary) }

    @ViewBuilder private func title(_ setback: Setback) -> some View {
        switch setback.bet {
        case "job_never":
            Text(job(setback.decision) + " never comes")
        case "job_late":
            Text(job(setback.decision) + " comes")
            field("bad_job_late", .age, width: 40)
            Text("years late")
            age(setback.age + (life.value("bad_job_late") ?? 0))
        case "job_short":
            Text(job(setback.decision) + " ends after")
            field("bad_job_years", .age, width: 40)
            Text("years")
            age(setback.age)
        case "job_less":
            Text(job(setback.decision) + " pays")
            field("bad_job_pay", .percent)
            Text("less")
            pay(setback, percent: 10_000 - (life.value("bad_job_pay") ?? 0))
        case "job_lost":
            Text("You lose your job at")
            field("bad_lost_age", .age, width: 40)
            Text("and earn")
            field("bad_lost_pay", .dollars, width: 84)
            Text(setback.next.isEmpty ? "from then on" : "until the next")
        case "job_replaced":
            Text("AI takes your job at")
            field("bad_ai_age", .age, width: 40)
            Text("and you earn")
            field("bad_ai_pay", .dollars, width: 84)
            Text("a year for good")
        case "marry_never":
            Text("You never get married")
        case "partner":
            Text("Your partner earns and brings only")
            field("bad_partner", .percent)
            Text("of what you expect")
        case "kids_early":
            Text("Kids come")
            field("bad_kids_early", .age, width: 40)
            Text("years early")
            age(max(setback.age - (life.value("bad_kids_early") ?? 0), life.firstAge))
        case "kids_cost":
            Text("Kids cost")
            field("bad_kids_cost", .percent)
            Text("more than you expect")
        case "divorce":
            Text("You divorce at")
            field("bad_divorce_age", .age, width: 40)
            Text("and lose")
            field("bad_divorce_share", .percent)
            Text("of your savings")
        case "partner_stops":
            Text("Your partner stops working at")
            field("bad_partner_stops", .age, width: 40)
        case "parent":
            Text("A parent needs care at")
            field("bad_parent_age", .age, width: 40)
            Text("and it costs you")
            field("bad_parent_cost", .dollars, width: 84)
        case "old_care":
            Text("You need")
            field("bad_care_years", .age, width: 36)
            Text("years of care at")
            field("bad_care_age", .age, width: 40)
            Text("for")
            field("bad_care_cost", .dollars, width: 84)
            Text("a year")
        case "flat":
            Text("Investments don't grow for the first")
            field("bad_flat_years", .age, width: 40)
            Text("years")
        case "creep":
            Text("Your spending creeps up")
            field("bad_creep", .percent)
            Text("a year, not \(LifeText.percent(life.value("creep") ?? 0))")
        case "creep_less":
            Text("Your spending creeps up only")
            field("good_creep", .percent)
            Text("not \(LifeText.percent(life.value("creep") ?? 0))")
        case "home_cost":
            Text("“\(setback.decision)” costs")
            field("bad_home_cost", .percent)
            Text("more")
        case "home_help":
            Text("Family adds")
            field("good_home_help", .dollars, width: 100)
            Text("toward your home")
            if let left = leftOfHelp(setback) { Text("\(LifeText.short(left)) left over").foregroundStyle(.secondary) }
        case "job_early":
            Text(job(setback.decision) + " comes")
            field("good_job_early", .age, width: 40)
            Text("years early")
            age(setback.age)
        case "side":
            Text("A side business brings")
            field("good_side_pay", .dollars, width: 84)
            Text("a year until")
            field("good_side_until", .age, width: 40)
        case "college_less":
            Text("College costs")
            field("good_college", .percent)
            Text("less")
        case "health":
            Text("A health problem at")
            field("bad_health_age", .age, width: 40)
            Text("costs you")
            field("bad_health_cost", .dollars, width: 84)
        case "crash":
            Text("The market falls")
            field("crash", .percent)
            Text("the year you stop working")
        case "inflation":
            Text("Inflation is")
            field("bad_inflation", .percent)
            Text("not \(LifeText.percent(life.inflation))")
        case "benefits":
            Text("Social Security pays nothing")
        case "job_more":
            Text(job(setback.decision) + " pays")
            field("good_job_pay", .percent, width: 78)
            Text("more")
            pay(setback, percent: 10_000 + (life.value("good_job_pay") ?? 0))
        case "partner_more":
            Text("Your partner earns and brings")
            field("good_partner", .percent)
            Text("more")
        case "windfall":
            Text("You come into")
            field("good_windfall", .dollars, width: 100)
            Text("at")
            field("good_windfall_age", .age, width: 40)
        case "growth_more":
            Text("Investments grow")
            field("good_growth", .percent)
            Text("a year, not \(LifeText.percent(life.value("growth") ?? 0))")
        case "inflation_less":
            Text("Inflation is only")
            field("good_inflation", .percent)
            Text("not \(LifeText.percent(life.inflation))")
        default:
            Text("Investments grow")
            field("bad_growth", .percent)
            Text("a year, not \(LifeText.percent(life.value("growth") ?? 0))")
        }
    }

    private func detail(_ setback: Setback) -> String {
        switch setback.bet {
        case "job_short": "After that, " + (setback.next.isEmpty ? "you earn what you earn now" : "“\(setback.next)” starts early")
        case "marry_never": "Everything else stays, kids and home included, so you'd pay for them alone"
        case "job_lost": "You find lower-paid work, by default half of what you make now, and the rest of your plan goes on as before" + (setback.next.isEmpty ? "" : ". On its own, that's until “\(setback.next)” starts")
        case "job_replaced": "No other job comes after that. This is pay before tax, in today's money, until you retire"
        case "kids_cost": "On top of the \(LifeText.short(setback.amount)) your plan has: daycare, school and college, and everything they add to your other costs. Housing stays the same"
        case "health": "One bill in today's money, after insurance. Include any pay you'd miss"
        case "crash": "It assumes you never win the loss back. The size follows your mix, with stocks falling 37% as they did in 2008"
        case "inflation": "Pay and costs rise with prices, so what hurts is that your investments buy less"
        case "windfall": "An inheritance, a company that sells, stock that takes off. After tax, in today's money"
        case "growth_more": "Until you stop working. If you set a growth rate for after that, it stays"
        case "inflation_less": "Pay and costs rise with prices, so what helps is that your investments buy more"
        case "divorce": "You keep the kids' costs and the home, and your partner's pay and Social Security stop. Alimony and lawyers aren't counted"
        case "partner_stops": "For good, such as to stay home with the kids. By default that's when the first one comes"
        case "parent": "One amount in today's money, however long it lasts"
        case "old_care": "In today's money. The default is about what a private nursing home room costs across the US. New York is closer to $190,000"
        case "flat": "From now on, whatever you expect after that"
        case "creep", "creep_less": "How much more you spend each year on top of inflation, while you work"
        case "home_cost": "The price goes up, and its taxes and fees with it"
        case "home_help": "A gift, so you don't pay it back. Anything the home doesn't need goes into your savings"
        case "side": "What's left after tax, in today's money, from now on. It goes on after you retire, until that age"
        case "college_less": "Scholarships, financial aid or a cheaper school"
        case "job_never", "job_late": "You keep the job you have until then"
        default: "Tick it to see it together with the others"
        }
    }

    private func heading(_ title: String, _ trailing: String) -> some View {
        HStack {
            Text(title).font(.headline)
            Spacer()
            Text(trailing).font(.callout).foregroundStyle(.secondary)
        }
        .padding(.horizontal, 8)
        .padding(.bottom, 4)
    }

    @ViewBuilder private func fix(_ item: String, @ViewBuilder _ label: () -> some View) -> some View {
        if let fix = life.fixes.first(where: { $0.item == item }) {
            TickRow(
                isTicked: life.isOn(item), color: .accentColor, effect: life.change(from: life.together, to: fix.alone),
                effectColor: color(of: fix.alone, against: life.together), whyMoot: life.whyMoot(fix)
            ) {
                store.setLife("base", "", life.ticking(fix))
            } label: {
                label()
            }
        }
    }

    private func color(of outcome: BetOutcome, against before: BetOutcome) -> Color {
        if ["no difference", "still never"].contains(life.change(from: before, to: outcome)) { return .secondary }
        return life.isWorse(outcome, than: before) ? Palette.critical : Palette.good
    }

    private func bet(_ setback: Setback) -> some View {
        TickRow(
            isTicked: setback.isTicked, color: BetKind(setback).color, effect: life.change(from: life.planned, to: setback.alone),
            effectColor: color(of: setback.alone, against: life.planned), whyMoot: life.whyMoot(setback)
        ) {
            store.setLife("base", "", life.ticking(setback))
        } label: {
            Image(systemName: BetKind(setback).icon).foregroundStyle(BetKind(setback).color).frame(width: 20)
            title(setback)
        }
        .help(help(setback))
    }

    private func help(_ setback: Setback) -> String {
        if setback.isMoot, !setback.blockedBy.isEmpty { return "Untick “\(life.label(item: setback.blockedBy))” and this counts again" }
        if !setback.isTicked, !setback.opposite.isEmpty, life.isOn(setback.opposite) { return "Takes the place of “\(life.label(item: setback.opposite))”" }
        return detail(setback)
    }

    private func leftOfHelp(_ setback: Setback) -> Int? {
        let shown = life.asTicked.first ?? life
        guard let home = shown.path.first(where: { $0.name == setback.decision }), let planned = life.path.first(where: { $0.name == setback.decision }) else { return nil }
        let left = Double((planned.value("asset_help") ?? 0) + (life.value("good_home_help") ?? 0)) - HomeSums(home, life: shown).price
        return left > 0 ? Int(left) : nil
    }

    private var home: Decision? { life.path.first { $0.ownsHome && life.start($0) > life.firstAge } }
    private var partnerStops: Int? { life.path.compactMap { $0.value("partner_until") }.max() }
    private var leaves: Bool { life.path.contains { ($0.value("leave") ?? 0) > 0 } }
    private var planB: [String] {
        ["plan_b_spend_less", "plan_b_spend_more"] + (leaves ? ["plan_b_leave_less"] : []) + (partnerStops == nil ? [] : ["plan_b_partner_works"])
            + (home == nil ? [] : homePlans)
    }
    private func cheaperFees(_ home: Decision) -> Int? {
        guard let fees = home.value(LifeItem.rent), let price = home.value("asset_price"), let cheaper = life.value("plan_b_home_price"), price > 0, cheaper != price else { return nil }
        return Int((Double(fees) * Double(cheaper) / Double(price)).rounded())
    }

    private let homePlans = ["plan_b_early_home", "plan_b_wait_home", "plan_b_cheaper_home", "plan_b_skip_home"]
    private var hasPlanB: Bool { life.fixes.contains { planB.contains($0.item) && life.isOn($0.item) && !$0.isMoot } }
    private var effect: String { life.retiring == nil ? "On its own" : "On its own, you'd retire" }

    private func shown(_ ranking: [String], isGood: Bool, most: Int, showsAll: Bool) -> [Setback] {
        let known = life.setbacks.filter { $0.isGood == isGood }
        let order = ranking.filter { bet in known.contains { $0.bet == bet } } + known.map(\.bet).filter { !ranking.contains($0) }
        return order.enumerated().compactMap { place, bet in
            known.first { $0.bet == bet && (showsAll || place < most || $0.isTicked) }
        }
    }

    private func bets(_ title: String, _ ranking: [String], isGood: Bool, most: Int, showsAll: Binding<Bool>) -> some View {
        let listed = shown(ranking, isGood: isGood, most: most, showsAll: showsAll.wrappedValue)
        let hidden = life.setbacks.filter { $0.isGood == isGood }.count - listed.count
        return VStack(alignment: .leading, spacing: 2) {
            heading(title, effect)
            ForEach(listed) { bet($0) }
            if hidden > 0 || showsAll.wrappedValue {
                Button { showsAll.wrappedValue.toggle() } label: {
                    Label(hidden > 0 ? "Show \(hidden) more" : "Show fewer", systemImage: hidden > 0 ? "chevron.down" : "chevron.up")
                }
                .buttonStyle(.link)
                .padding(.horizontal, 8)
                .padding(.top, 6)
                .help(hidden > 0 ? "The ones that move your retirement most are shown first. These move it less" : "Keep only the ones that move your retirement most, and any you ticked")
            }
        }
    }

    private var fixes: some View {
        VStack(alignment: .leading, spacing: 2) {
            heading("What you'd do about it", life.retiring == nil ? "On top of that" : "On top of that, you'd retire")
            fix("plan_b_spend_less") {
                Text("Spend")
                field("plan_b_spending", .percent)
                Text("less, except on housing and kids")
            }
            fix("plan_b_spend_more") {
                Text("Spend")
                field("plan_b_spending_more", .percent)
                Text("more, except on housing and kids")
            }
            if leaves {
                fix("plan_b_leave_less") {
                    Text("Leave only")
                    field("plan_b_leave", .dollars, width: 100)
                    Text("behind")
                }
            }
            if let partnerStops {
                fix("plan_b_partner_works") {
                    Text("Your partner works until you're")
                    field("plan_b_partner_until", .age, width: 40)
                    Text("not \(partnerStops)")
                }
            }
            if let home {
                fix("plan_b_early_home") {
                    Text("“\(home.name)”")
                    field("plan_b_home_early", .age, width: 40)
                    Text("years earlier")
                    age(max(life.start(home) - (life.value("plan_b_home_early") ?? 0), life.firstAge))
                }
                .help("You stop renting then, and pay what's due up front from what you've saved by that age")
                fix("plan_b_wait_home") {
                    Text("“\(home.name)”")
                    field("plan_b_home_wait", .age, width: 40)
                    Text("years later")
                    age(life.start(home) + (life.value("plan_b_home_wait") ?? 0))
                }
                .help("You keep renting until then, for the rent in your plan")
                fix("plan_b_cheaper_home") {
                    Text("“\(home.name)” for")
                    field("plan_b_home_price", .dollars, width: 100)
                    Text("not \(LifeText.short(home.value("asset_price") ?? 0))")
                    if let fees = cheaperFees(home) { Text("taxes and fees \(LifeText.short(fees))").foregroundStyle(.secondary) }
                }
                fix("plan_b_skip_home") {
                    Text("Skip “\(home.name)” and rent for")
                    MonthlyField(entry: life.entry("plan_b_rent"), width: 76) { store.setLife("base", "", "plan_b_rent", $0) }
                    Text("a month")
                }
                .help("Only counts if you haven't bought it by then. Starts from the rent you'd be paying just before you buy")
            }
        }
    }

    private func short(_ outcome: BetOutcome) -> String {
        guard let retiring = life.retiring else { return outcome.runsOut.map { "\($0)" } ?? "\(life.lastAge)+" }
        if let age = outcome.earliest { return "\(age)" }
        return outcome.runsOut.map { $0 < life.start(retiring) ? "Broke at \($0)" : "Never" } ?? "Never"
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
            Text(isMove ? change : change == "no difference" ? "No difference" : outcome == nil || before == nil ? hint : "")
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
        guard let home, life.isOn("plan_b_skip_home"), life.isWorse(life.withPlanB, than: life.together), let rent = life.value("plan_b_rent") else { return nil }
        let sums = HomeSums(home, life: life)
        let owning = Int(sums.monthly) * 12 + (home.value("set:expense:Rent / owning") ?? 0)
        guard rent > owning else { return nil }
        return "Renting at \(LifeText.perMonth(rent)) a month costs more than owning at \(LifeText.perMonth(owning)), once you've paid \(LifeText.short(Int(sums.upFront))) up front. Try a lower rent."
    }

    private var last: BetOutcome { hasPlanB ? life.withPlanB : life.together }

    private var answer: some View {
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
                    step("And you act", hasPlanB ? life.withPlanB : nil, against: life.together, hint: "tick what you'd do")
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

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                Text("What could change your plan").font(.title2).fontWeight(.semibold)
                Text("Tick as many as you like. What can't matter with the rest turns grey and says why. Your plan stays as it is.").foregroundStyle(.secondary)
                Spacer()
                Button("Untick all") {
                    store.setLife("base", "", (life.ticked.map(\.item) + planB).map { ($0, "") })
                }
                .disabled(life.ticked.isEmpty && !hasPlanB)
            }
            answer
            HStack(alignment: .top, spacing: 32) {
                bets("What could go wrong", wrongRanked, isGood: false, most: BetsTable.mostWrong, showsAll: $showsAllWrong)
                    .frame(maxWidth: .infinity, alignment: .topLeading)
                VStack(alignment: .leading, spacing: 20) {
                    bets("What could go right", rightRanked, isGood: true, most: BetsTable.mostRight, showsAll: $showsAllRight)
                    fixes
                }
                .frame(maxWidth: .infinity, alignment: .topLeading)
            }
        }
        .monospacedDigit()
        .environment(\.highlightsTyped, true)
    }
}
