import SwiftUI

struct LifeResults: View {
    let life: Life
    let shown: Life
    let ticked: [String]
    let open: (String) -> Void
    @EnvironmentObject private var store: Store
    @Environment(\.colorScheme) private var colorScheme
    @AppStorage("lifeDollars") private var dollars = Dollars.today
    @State private var showsYears = UserDefaults.standard.bool(forKey: "opensYears")

    private var color: Color { Palette.categorical(0, colorScheme) }
    private var isTicked: Bool { !ticked.isEmpty }

    private var notices: some View {
        Group {
            if let gap = shown.shortfall {
                WarningLine(
                    text: "You'd spend more than you take home "
                        + (gap.firstAge == gap.lastAge ? "at \(gap.firstAge)" : "between \(gap.firstAge) and \(gap.lastAge)")
                        + ", by up to \(Format.dollars(gap.worst / 12)) a month in today's money. It comes out of your savings.")
            } else {
                Text("Your pay covers what you spend in every working year, give or take $1,000.").font(.callout).foregroundStyle(.secondary)
            }
        }
        .lineLimit(1)
        .frame(height: 18, alignment: .leading)
    }

    private func budget(_ index: Int) -> AnyView {
        let budget = Budget.at(shown.stages[index], after: index == 0 ? nil : shown.stages[index - 1], in: shown, dollars: dollars)
        return AnyView(
            BudgetTable(
                budget: isTicked ? budget.readOnly : budget, creep: shown.value("creep") ?? 0,
                inflation: dollars == .actual ? shown.inflation : nil, canShorten: true, save: store.saveCost,
                open: { name in if life.decisions.contains(where: { $0.name == name }) { open(name) } })
                .environment(\.isRoomy, true))
    }

    private var stages: some View {
        StageTable(
            stages: shown.stages(in: dollars), events: shown.events, inflation: shown.inflation, ticked: ticked,
            thanNow: shown.stages.map { BudgetCheck.thanNow($0.spent, shown.spentNow) }, dollars: $dollars, detail: budget)
    }

    @ViewBuilder private var years: some View {
        let events = shown.events
        DisclosureTitle(isShown: $showsYears) {
            Text("Year by year").font(.title2).fontWeight(.semibold)
            PlanTag(isTicked: isTicked)
            Text(dollars == .today ? "in today's money, so pay that keeps up with inflation looks flat" : dollars.phrase).foregroundStyle(.secondary)
        }
        .help("Every year, with what you have saved by then, and a chart of it")
        if showsYears, let plan = shown.steps.last {
            Sealed { SavingsTable(years: plan.years, starts: shown.yearNotes, dollars: dollars).equatable() }
            ChartLegend(life: shown, plan: plan, color: color, dollars: dollars, isTicked: isTicked)
            Sealed { LifeChart(life: shown, plan: plan, events: events, color: color, dollars: dollars, opened: Binding(get: { "" }, set: open)) }
        }
    }

    var body: some View {
        notices
        if !shown.stages.isEmpty { stages.anchored("stages") }
        years
    }
}
