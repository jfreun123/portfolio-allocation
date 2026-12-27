import SwiftUI

struct BetRow: View {
    let life: Life
    let store: Store
    let setback: Setback

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat = 66) -> some View {
        AmountField(entry: life.entry(item), unit: unit, width: width) { store.setLife("base", "", item, $0) }
    }

    private func job(_ name: String) -> String {
        let pay = life.path.first { $0.name == name }?.pay?.total
        return pay.map { "The \(LifeText.short($0)) job" } ?? name
    }

    private func pay(percent: Int) -> some View {
        let planned = life.path.first { $0.name == setback.decision }?.pay?.total ?? 0
        return Text("so \(LifeText.short(planned / 10_000 * percent))").foregroundStyle(.secondary)
    }

    private func age(_ age: Int) -> some View { Text("at \(age)").foregroundStyle(.secondary) }

    @ViewBuilder private var title: some View {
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
            pay(percent: 10_000 - (life.value("bad_job_pay") ?? 0))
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
            if let left = leftOfHelp { Text("\(LifeText.short(left)) left over").foregroundStyle(.secondary) }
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
            pay(percent: 10_000 + (life.value("good_job_pay") ?? 0))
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

    private var detail: String {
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

    private var help: String {
        if setback.isMoot, !setback.blockedBy.isEmpty { return "Untick “\(life.label(item: setback.blockedBy))” and this counts again" }
        if !setback.isTicked, !setback.opposite.isEmpty, life.isOn(setback.opposite) { return "Takes the place of “\(life.label(item: setback.opposite))”" }
        return detail
    }

    private var leftOfHelp: Int? {
        let shown = life.asTicked.first ?? life
        guard let home = shown.path.first(where: { $0.name == setback.decision }), let planned = life.path.first(where: { $0.name == setback.decision }) else { return nil }
        let left = Double((planned.value("asset_help") ?? 0) + (life.value("good_home_help") ?? 0)) - HomeSums(home, life: shown).price
        return left > 0 ? Int(left) : nil
    }

    var body: some View {
        TickRow(
            isTicked: setback.isTicked, color: BetKind(setback).color, effect: life.change(from: life.planned, to: setback.alone),
            effectColor: life.color(of: setback.alone, against: life.planned), whyMoot: life.whyMoot(setback)
        ) {
            store.setLife("base", "", life.ticking(setback))
        } label: {
            Image(systemName: BetKind(setback).icon).foregroundStyle(BetKind(setback).color).frame(width: 20)
            title
        }
        .help(help)
    }
}
