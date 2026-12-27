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
            .help("A bet: mostly out of your control. “How your bets could turn out” shows what happens if it goes worse or better")
    }
}

extension Life {
    private static let clashes: [Set<String>] = [
        ["job_never", "job_late"], ["job_never", "job_short"], ["job_never", "job_more"], ["job_never", "job_less"], ["job_less", "job_more"], ["marry_never", "partner"],
        ["marry_never", "partner_more"], ["partner", "partner_more"], ["growth", "growth_more"], ["inflation", "inflation_less"],
    ]

    func isOn(_ item: String) -> Bool { (value(item) ?? 0) != 0 }

    var planned: BetOutcome { BetOutcome(runsOut: steps.last?.runsOut, earliest: retiring?.earliest) }

    var ticked: [Setback] { setbacks.filter(\.isTicked) }

    func ticking(_ setback: Setback) -> [(item: String, value: String)] {
        let ruledOut = ticked.filter { other in !setback.isTicked && Life.clashes.contains([setback.bet, other.bet]) }
        return [(setback.item, setback.isTicked ? "" : "1")] + ruledOut.map { ($0.item, "") }
    }

    func answer(_ outcome: BetOutcome) -> String {
        guard retiring != nil else { return outcome.runsOut.map { "Your money runs out at \($0)" } ?? "Your money lasts to \(lastAge)" }
        return outcome.earliest.map { "You can retire at \($0)" } ?? "You could never retire"
    }

    func change(from before: BetOutcome, to after: BetOutcome) -> String {
        guard retiring != nil else {
            return before.runsOut == after.runsOut ? "no difference" : after.runsOut.map { "money runs out at \($0)" } ?? "money lasts"
        }
        guard let age = after.earliest else { return before.earliest != nil ? "never" : before.runsOut == after.runsOut ? "no difference" : "still never" }
        guard let planned = before.earliest else { return "at \(age)" }
        let years = abs(age - planned)
        return years == 0 ? "no difference" : "\(years) \(years == 1 ? "year" : "years") \(age > planned ? "later" : "sooner")"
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
    let toggle: () -> Void
    @ViewBuilder let label: Label

    var body: some View {
        HStack(spacing: 8) {
            Button(action: toggle) {
                Image(systemName: isTicked ? "checkmark.square.fill" : "square")
                    .font(.title3)
                    .foregroundStyle(isTicked ? color : .secondary)
            }
            .buttonStyle(.plain)
            .accessibilityAddTraits(isTicked ? .isSelected : [])
            HStack(spacing: 6) { label }
            Spacer(minLength: 8)
            Text(effect).foregroundStyle(effectColor)
        }
        .lineLimit(1)
        .frame(height: 32)
        .padding(.horizontal, 8)
        .background(RoundedRectangle(cornerRadius: 6).fill(isTicked ? color.opacity(0.14) : .clear))
        .contentShape(Rectangle())
        .onTapGesture(perform: toggle)
    }
}

struct BetsTable: View {
    let life: Life
    let store: Store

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
            Text(setback.next.isEmpty ? "from then on" : "until your next job")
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
            Text("Daycare, school and college cost")
            field("bad_kids_cost", .percent)
            Text("more")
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
            field("good_job_pay", .percent)
            Text("more")
            pay(setback, percent: 10_000 + (life.value("good_job_pay") ?? 0))
        case "partner_more":
            Text("Your partner earns and brings")
            field("good_partner", .percent)
            Text("more")
        case "windfall":
            Text("You come into")
            field("good_windfall", .dollars, width: 84)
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
        case "kids_cost": "On top of the \(LifeText.short(setback.amount)) your plan has for both kids. Food, rent and the rest stay the same"
        case "health": "One bill in today's money, after insurance. Include any pay you'd miss"
        case "crash": "It assumes you never win the loss back. The size follows your mix, with stocks falling 37% as they did in 2008"
        case "inflation": "Pay and costs rise with prices, so what hurts is that your investments buy less"
        case "windfall": "An inheritance, a company that sells, stock that takes off. After tax, in today's money"
        case "growth_more": "Until you stop working. If you set a growth rate for after that, it stays"
        case "inflation_less": "Pay and costs rise with prices, so what helps is that your investments buy more"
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

    private func fix(_ item: String, clashing: String? = nil, @ViewBuilder _ label: () -> some View) -> some View {
        let alone = life.fixes.first { $0.item == item }?.alone ?? life.together
        return TickRow(isTicked: life.isOn(item), color: .accentColor, effect: life.change(from: life.together, to: alone), effectColor: color(of: alone, against: life.together)) {
            store.setLife("base", "", [(item, life.isOn(item) ? "" : "1")] + (clashing.map { [($0, "")] } ?? []))
        } label: {
            label()
        }
    }

    private func color(of outcome: BetOutcome, against before: BetOutcome) -> Color {
        if ["no difference", "still never"].contains(life.change(from: before, to: outcome)) { return .secondary }
        return life.isWorse(outcome, than: before) ? Palette.critical : Palette.good
    }

    private func bet(_ setback: Setback) -> some View {
        TickRow(
            isTicked: setback.isTicked, color: BetKind(setback).color, effect: life.change(from: life.planned, to: setback.alone),
            effectColor: color(of: setback.alone, against: life.planned)
        ) {
            store.setLife("base", "", life.ticking(setback))
        } label: {
            Image(systemName: BetKind(setback).icon).foregroundStyle(BetKind(setback).color).frame(width: 20)
            title(setback)
        }
        .help(detail(setback))
    }

    private var home: Decision? { life.path.first(where: \.ownsHome) }
    private var leaves: Bool { life.path.contains { ($0.value("leave") ?? 0) > 0 } }
    private var hasPlanB: Bool {
        life.isOn("plan_b_spend_less") || life.isOn("plan_b_spend_more") || (leaves && life.isOn("plan_b_leave_less")) || (home != nil && life.isOn("plan_b_skip_home"))
    }

    private var choices: some View {
        VStack(alignment: .leading, spacing: 2) {
            let effect = life.retiring == nil ? "On its own" : "On its own, you'd retire"
            heading("What could go wrong", effect)
            ForEach(life.setbacks.filter { !$0.isGood }) { bet($0) }
            heading("What could go right", effect).padding(.top, 14)
            ForEach(life.setbacks.filter(\.isGood)) { bet($0) }
            heading("What you'd do about it", effect).padding(.top, 14)
            fix("plan_b_spend_less", clashing: "plan_b_spend_more") {
                Text("Spend")
                field("plan_b_spending", .percent)
                Text("less, except on housing and kids")
            }
            fix("plan_b_spend_more", clashing: "plan_b_spend_less") {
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
            if let home {
                fix("plan_b_skip_home") {
                    Text("Skip “\(home.name)” and rent for")
                    MonthlyField(entry: life.entry("plan_b_rent"), width: 76) { store.setLife("base", "", "plan_b_rent", $0) }
                    Text("a month")
                }
                .help("Only counts if you haven't bought it by then. Starts from the rent you'd be paying just before you buy")
            }
        }
    }

    @ViewBuilder private func result(_ title: String, _ outcome: BetOutcome, against before: BetOutcome, _ comparison: String) -> some View {
        let change = life.change(from: before, to: outcome)
        let isWorse = life.isWorse(outcome, than: before)
        let isBad = life.retiring != nil ? outcome.earliest == nil : outcome.runsOut != nil
        VStack(alignment: .leading, spacing: 4) {
            Text(title).foregroundStyle(.secondary)
            Text(life.answer(outcome)).font(.largeTitle).fontWeight(.semibold).foregroundStyle(isBad ? Palette.critical : .primary)
            if change.hasSuffix("later") || change.hasSuffix("sooner") {
                Text(change + " " + comparison).fontWeight(.medium).foregroundStyle(isWorse ? Palette.critical : Palette.good)
            } else if change == "no difference" {
                Text("No difference").foregroundStyle(.secondary)
            } else if change == "still never", let was = before.runsOut {
                Text("But your money lasts to \(outcome.runsOut ?? life.lastAge), not \(was)").fontWeight(.medium)
            }
        }
    }

    private var roomToSpend: String? {
        guard let retiring = life.retiring else { return nil }
        let age = life.start(retiring)
        guard let room = life.room else { return "Spending less wouldn't be enough to retire at \(age), as planned." }
        let since = life.ticked.map(\.age).min() ?? life.firstAge
        if room == 0 { return "Retiring at \(age), as planned, just works." }
        return room > 0
            ? "Or still retire at \(age), as planned, and spend \(room)% more from \(since) on."
            : "To still retire at \(age), as planned, you'd spend \(-room)% less from \(since) on."
    }

    private var rentCostsMore: String? {
        guard let home, life.isOn("plan_b_skip_home"), life.isWorse(life.withPlanB, than: life.together), let rent = life.value("plan_b_rent") else { return nil }
        let sums = HomeSums(home, life: life)
        let owning = Int(sums.monthly) * 12 + (home.value("set:expense:Rent / owning") ?? 0)
        guard rent > owning else { return nil }
        return "Renting at \(LifeText.perMonth(rent)) a month costs more than owning at \(LifeText.perMonth(owning)), once you've paid \(LifeText.short(Int(sums.upFront))) up front. Try a lower rent."
    }

    private var answer: some View {
        let count = life.ticked.count
        return VStack(alignment: .leading, spacing: 10) {
            if count == 0 {
                Text("If everything goes to plan").foregroundStyle(.secondary)
                Text(life.answer(life.planned)).font(.largeTitle).fontWeight(.semibold)
            } else {
                result(count == 1 ? "If this happens" : count == 2 ? "If both happen" : "If all \(count) happen", life.together, against: life.planned, "than your plan")
                if let age = life.together.runsOut { Text("If you changed nothing, your money would run out at \(age).").foregroundStyle(.secondary) }
            }
            Divider()
            BetStory(life: life)
            Divider()
            if let roomToSpend {
                Text(roomToSpend)
                    .font(.title3)
                    .fontWeight(.medium)
                    .fixedSize(horizontal: false, vertical: true)
                    .help("Everything but housing, daycare, school and college, with your money still lasting to \(life.lastsTo)")
            }
            if hasPlanB {
                Divider()
                result(count == 0 ? "If you did this anyway" : "And you do something about it", life.withPlanB, against: life.together, "than doing nothing")
                if let rentCostsMore { Text(rentCostsMore).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true) }
            } else if count > 0 {
                Divider()
                Text("Tick what you'd do about it to see what changes.").foregroundStyle(.secondary)
            }
            Spacer(minLength: 0)
        }
        .padding(16)
        .frame(maxWidth: 440, maxHeight: .infinity, alignment: .topLeading)
        .background(RoundedRectangle(cornerRadius: 10).fill(Color.secondary.opacity(0.08)))
        .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(Color.secondary.opacity(0.35)))
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                Text("How your bets could turn out").font(.title2).fontWeight(.semibold)
                Text("Tick as many as you like. The tables below follow, and your plan stays as it is.").foregroundStyle(.secondary)
                Spacer()
                Button("Untick all") {
                    store.setLife("base", "", (life.ticked.map(\.item) + ["plan_b_spend_less", "plan_b_spend_more", "plan_b_leave_less", "plan_b_skip_home"]).map { ($0, "") })
                }
                .disabled(life.ticked.isEmpty && !hasPlanB)
            }
            HStack(alignment: .top, spacing: 24) {
                choices.frame(width: 610)
                answer
                Spacer(minLength: 0)
            }
            .fixedSize(horizontal: false, vertical: true)
        }
        .monospacedDigit()
        .environment(\.highlightsTyped, true)
    }
}
