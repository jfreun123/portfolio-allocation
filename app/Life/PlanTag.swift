import SwiftUI

extension Life {
    var tickedLabels: [String] {
        let fixes = [
            ("plan_b_spend_less", "You spend \(LifeText.percent(value("plan_b_spending") ?? 0)) less"),
            ("plan_b_spend_more", "You spend \(LifeText.percent(value("plan_b_spending_more") ?? 0)) more"),
            ("plan_b_leave_less", "You leave \(LifeText.short(value("plan_b_leave") ?? 0)) behind"),
            ("plan_b_skip_home", "You rent instead of buying"),
        ]
        return ticked.map(label) + fixes.filter { isOn($0.0) }.map(\.1)
    }

    func label(_ setback: Setback) -> String {
        let percent = { (item: String) in LifeText.percent(self.value(item) ?? 0) }
        let job = "The \(path.first { $0.name == setback.decision }?.pay.map { LifeText.short($0.total) } ?? "new") job"
        switch setback.bet {
        case "job_never": return job + " never comes"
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
            .help(isTicked ? "Includes everything you ticked under “How your bets could turn out”" : "Nothing is ticked under “How your bets could turn out”, so this is your plan as it is")
    }
}

struct TickedLine: View {
    let ticked: [String]

    var body: some View {
        Text(ticked.isEmpty ? "Tick a bet above and this follows it." : ticked.joined(separator: "  ·  "))
            .foregroundStyle(ticked.isEmpty ? .secondary : .primary)
            .fixedSize(horizontal: false, vertical: true)
    }
}
