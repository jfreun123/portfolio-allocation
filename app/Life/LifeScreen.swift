import SwiftUI

struct LifeScreen: View {
    let life: Life
    let scrolls: Bool
    @EnvironmentObject private var store: Store
    @Environment(\.colorScheme) private var colorScheme
    @AppStorage("lifeDollars") private var dollars = Dollars.today
    @State private var opened: String
    @State private var showsBudget: Bool
    @State private var showsYears = false
    @State private var showsYnab = false
    @State private var isWide = true

    private static let widthForColumns: CGFloat = 1144

    init(life: Life, scrolls: Bool = true, opens: String = "", showsBudget: Bool = true) {
        self.life = life
        self.scrolls = scrolls
        _opened = State(initialValue: opens)
        _showsBudget = State(initialValue: showsBudget)
    }

    private var plan: LifeStep? { life.steps.last }
    private var color: Color { Palette.categorical(0, colorScheme) }
    private var panelHeight: CGFloat { CGFloat(life.expenses.count * 28 + 292) }

    private var panel: some View {
        let edit = life.decisions.first { $0.name == opened }.map { DecisionEdit(store: store, decision: $0) }
        return VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 14) {
                HStack(spacing: 8) {
                    Text(edit?.decision.name ?? (opened == Life.expected ? Life.expectedTitle : Life.nowTitle)).font(.headline).lineLimit(1)
                    if let kind = life.bet(on: edit?.decision.name ?? opened) { BetMark(kind: kind) }
                }
                Spacer()
                if let edit {
                    DecisionControls(edit: edit, opened: $opened)
                } else if opened != Life.expected {
                    Button("Fill in from YNAB…") { showsYnab = true }
                        .help("Replace these expenses with what you really spent over the last 12 months")
                        .sheet(isPresented: $showsYnab) { YnabSheet(life: life) }
                }
            }
            .frame(height: 46)
            .padding(.horizontal, 16)
            Divider()
            Group {
                if let edit {
                    Sealed { DecisionEditor(life: life, edit: edit, opened: $opened, showsBudget: $showsBudget) }
                } else if opened == Life.expected {
                    Sealed { NowSettings(life: life, store: store) }
                } else {
                    Sealed { NowEditor(life: life, store: store) }
                }
            }
            .id(opened)
            .environment(\.highlightsTyped, true)
            .fixedSize(horizontal: false, vertical: true)
            .frame(minHeight: panelHeight, alignment: .topLeading)
            .padding(16)
            .frame(maxWidth: .infinity, alignment: .topLeading)
        }
        .background(RoundedRectangle(cornerRadius: 10).fill(color.opacity(0.08)))
        .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(color.opacity(0.3)))
    }

    private var list: some View {
        DecisionList(life: life, store: store, color: color, opened: $opened)
    }

    private var decisions: some View {
        Group {
            if isWide {
                HStack(alignment: .top, spacing: 24) {
                    Sealed { list.frame(width: 450) }
                    Sealed { panel }
                }
            } else {
                VStack(alignment: .leading, spacing: 20) {
                    Sealed { list }
                    Sealed { panel }
                }
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .background {
            GeometryReader { space in
                Color.clear
                    .onAppear { isWide = space.size.width >= LifeScreen.widthForColumns }
                    .onChange(of: space.size.width) { isWide = space.size.width >= LifeScreen.widthForColumns }
            }
        }
    }

    @ViewBuilder private var notices: some View {
        if let gap = life.shortfall {
            WarningLine(
                text: "You'd spend more than you take home "
                    + (gap.firstAge == gap.lastAge ? "at \(gap.firstAge)" : "between \(gap.firstAge) and \(gap.lastAge)")
                    + ", by up to \(Format.dollars(gap.worst / 12)) a month in today's money. It comes out of your savings.")
        }
    }

    private var shown: Life { life.asTicked.first ?? life }
    private var isTicked: Bool { !life.asTicked.isEmpty }

    private func budget(_ index: Int) -> AnyView {
        let budget = Budget.at(shown.stages[index], after: index == 0 ? nil : shown.stages[index - 1], in: shown, dollars: dollars)
        return AnyView(
            BudgetTable(
                budget: isTicked ? budget.readOnly : budget, creep: shown.value("creep") ?? 0,
                inflation: dollars == .actual ? shown.inflation : nil, canShorten: true, save: store.saveCost,
                open: { name in if life.decisions.contains(where: { $0.name == name }) { opened = name } }))
    }

    private var stages: some View {
        StageTable(
            stages: shown.stages(in: dollars), events: shown.events, inflation: shown.inflation, ticked: isTicked ? life.tickedLabels : [],
            dollars: $dollars, detail: budget)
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
            Sealed { SavingsTable(years: plan.years, starts: events, dollars: dollars).equatable() }
            ChartLegend(life: shown, plan: plan, color: color, dollars: dollars, isTicked: isTicked)
            Sealed { LifeChart(life: shown, plan: plan, events: events, color: color, dollars: dollars, opened: $opened) }
        }
    }

    @ViewBuilder private var results: some View {
        notices
        if !life.setbacks.isEmpty { Sealed { BetsTable(life: life, store: store) } }
        if !shown.stages.isEmpty { stages }
        years
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 20) {
                if life.steps.isEmpty {
                    Text("Add your date of birth under “\(Life.expectedTitle)” to see where you end up.").font(.title3)
                } else {
                    LifeAnswer(life: life, plan: plan, opened: $opened)
                }
                Sealed { decisions }
                if !life.steps.isEmpty { results }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
