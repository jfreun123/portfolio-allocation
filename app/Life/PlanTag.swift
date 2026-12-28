import SwiftUI

extension Life {
    var fixLabels: [(item: String, text: String)] {
        [
            ("plan_b_retire", "You retire at \(value("plan_b_retire_age") ?? 0)"),
            ("plan_b_spend_less", "You spend \(LifeText.percent(value("plan_b_spending") ?? 0)) less"),
            ("plan_b_spend_more", "You spend \(LifeText.percent(value("plan_b_spending_more") ?? 0)) more"),
            ("plan_b_leave_less", "You leave \(LifeText.short(value("plan_b_leave") ?? 0)) behind"),
            ("plan_b_partner_works", "Your partner works until \(value("plan_b_partner_until") ?? 0)"),
            ("plan_b_early_home", "You buy \(value("plan_b_home_early") ?? 0) years earlier"),
            ("plan_b_wait_home", "You buy \(value("plan_b_home_wait") ?? 0) years later"),
            ("plan_b_cheaper_home", "You buy for \(LifeText.short(value("plan_b_home_price") ?? 0))"),
            ("plan_b_cap_rent", "You never pay more than \(LifeText.perMonth(value("plan_b_rent") ?? 0)) a month in rent"),
            ("plan_b_skip_home", "You rent instead of buying"),
        ]
    }

    var tickedLabels: [String] {
        let counts = Set(fixes.filter { !$0.isMoot && isOn($0.item) }.map(\.item))
        return counted.map(label) + fixLabels.filter { counts.contains($0.item) }.map(\.text)
    }

    func label(_ setback: Setback) -> String {
        let percent = { (item: String) in LifeText.percent(self.value(item) ?? 0) }
        let job = "The \(path.first { $0.name == setback.decision }?.pay.map { LifeText.short($0.total) } ?? "new") job"
        switch setback.bet {
        case "job_never": return job + " never comes"
        case "job_early": return job + " comes \(value("good_job_early") ?? 0) years early"
        case "side": return "A side business brings \(LifeText.short(value("good_side_pay") ?? 0))"
        case "divorce": return "You divorce at \(setback.age)"
        case "partner_stops": return "Your partner stops working at \(setback.age)"
        case "college_less": return "College costs \(percent("good_college")) less"
        case "parent": return "A parent needs care at \(setback.age)"
        case "old_care": return "You need care at \(setback.age)"
        case "flat": return "No growth for \(value("bad_flat_years") ?? 0) years"
        case "creep": return "Spending creeps up \(percent("bad_creep"))"
        case "creep_less": return "Spending creeps up \(percent("good_creep"))"
        case "home_cost": return "The home costs \(percent("bad_home_cost")) more"
        case "home_help": return homePaidByFamily.map { "Family pays all \(LifeText.short($0)) of the home" } ?? "Family adds \(LifeText.short(value("good_home_help") ?? 0)) for the home"
        case "job_late": return job + " comes \(value("bad_job_late") ?? 0) years late"
        case "job_short": return job + " ends after \(value("bad_job_years") ?? 0) years"
        case "job_less": return job + " pays \(percent("bad_job_pay")) less"
        case "job_lost": return "You lose your job at \(setback.age)"
        case "job_replaced": return "AI takes your job at \(setback.age)"
        case "job_more": return job + " pays \(percent("good_job_pay")) more"
        case "marry_never": return "You never get married"
        case "partner": return "Your partner brings \(percent("bad_partner"))"
        case "partner_more": return "Your partner brings \(percent("good_partner")) more"
        case "kids_early": return "Kids come \(value("bad_kids_early") ?? 0) years early"
        case "kids_cost": return "Kids cost \(percent("bad_kids_cost")) more"
        case "health": return "A health problem at \(setback.age)"
        case "windfall": return "You come into \(LifeText.short(value("good_windfall") ?? 0)) at \(setback.age)"
        case "crash": return "The market falls \(percent("crash")) when you retire"
        case "inflation": return "Inflation is \(percent("bad_inflation"))"
        case "inflation_less": return "Inflation is \(percent("good_inflation"))"
        case "benefits": return "No Social Security"
        case "growth": return "Investments grow \(percent("bad_growth"))"
        default: return "Investments grow \(percent("good_growth"))"
        }
    }
}

struct PlanTag: View {
    let isTicked: Bool

    var body: some View {
        Text(isTicked ? "WITH WHAT YOU TICKED" : "YOUR PLAN")
            .font(.caption)
            .fontWeight(.bold)
            .padding(.horizontal, 8)
            .padding(.vertical, 3)
            .background(Capsule().fill(isTicked ? Palette.workBet.opacity(0.3) : Color.secondary.opacity(0.15)))
            .fixedSize()
            .help(isTicked ? "Includes everything you ticked under “What could change it”" : "Your plan as it is, without anything you ticked under “What could change it”")
    }
}

struct TickedLine: View {
    let ticked: [String]

    var body: some View {
        Text(ticked.isEmpty ? "Your plan, without anything you ticked under “What could change it”." : ticked.joined(separator: "  ·  "))
            .foregroundStyle(ticked.isEmpty ? .secondary : .primary)
            .fixedSize(horizontal: false, vertical: true)
    }
}
