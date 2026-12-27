import SwiftUI

struct LifeScreen: View {
    let life: Life
    let scrolls: Bool
    @EnvironmentObject private var store: Store
    @Environment(\.colorScheme) private var colorScheme
    @AppStorage("lifeShowsCrash") private var showsCrash = false
    @AppStorage("lifeDollars") private var dollars = Dollars.today
    @State private var opened: String
    @State private var showsBudget: Bool
    @State private var showsDetails = false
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

    private var crash: LifeStep? { showsCrash ? life.crashed.first : nil }
    private var plan: LifeStep? { crash ?? life.steps.last }
    private var color: Color { Palette.categorical(0, colorScheme) }
    private var panelHeight: CGFloat { CGFloat(life.expenses.count * 28 + 292) }

    private var panel: some View {
        let edit = life.decisions.first { $0.name == opened }.map { DecisionEdit(store: store, decision: $0) }
        return VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 14) {
                Text(edit?.decision.name ?? "What I do now").font(.headline).lineLimit(1)
                Spacer()
                if let edit {
                    DecisionControls(edit: edit, opened: $opened)
                } else {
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
                } else {
                    Sealed { NowEditor(life: life, store: store, showsDetails: $showsDetails) }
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
        DecisionList(life: life, store: store, color: color, hasCrash: crash != nil, opened: $opened)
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

    private var notices: some View {
        HStack(alignment: .firstTextBaseline) {
            if let gap = life.shortfall {
                WarningLine(
                    text: "You'd spend more than you take home "
                        + (gap.firstAge == gap.lastAge ? "at \(gap.firstAge)" : "between \(gap.firstAge) and \(gap.lastAge)")
                        + ", by up to \(Format.dollars(gap.worst / 12)) a month in today's money. It comes out of your savings.")
            }
            Spacer()
            if let struck = life.crashed.first {
                Toggle("Show a \(life.fall) crash at \(life.start(struck))", isOn: $showsCrash)
                    .toggleStyle(.checkbox)
                    .help("Adds a crash the year you stop working to the chart and the table. It assumes you never win the loss back. The size follows your mix, with stocks falling 37% as they did in 2008")
            }
        }
    }

    private func stages(_ events: [Int: String]) -> some View {
        StageTable(stages: life.stages(in: dollars), events: events, inflation: life.inflation, dollars: $dollars) { index in
            let budget = Budget.at(life.stages[index], after: index == 0 ? nil : life.stages[index - 1], in: life, dollars: dollars)
            return AnyView(BudgetTable(budget: budget, creep: life.value("creep") ?? 0, inflation: dollars == .actual ? life.inflation : nil, save: store.saveCost, open: { opened = $0 }))
        }
    }

    @ViewBuilder private func years(_ events: [Int: String]) -> some View {
        DisclosureTitle(isShown: $showsYears) {
            Text("Year by year").font(.title2).fontWeight(.semibold)
            Text(dollars == .today ? "in today's money, so pay that keeps up with inflation looks flat" : dollars.phrase).foregroundStyle(.secondary)
        }
        .help("Every year of your plan, with what you have saved by then, and a chart of it")
        if showsYears, let plan {
            Sealed { SavingsTable(years: plan.years, starts: events, dollars: dollars).equatable() }
            ChartLegend(life: life, plan: plan, hasCrash: crash != nil, color: color, dollars: dollars)
            Sealed { LifeChart(life: life, plan: plan, events: events, color: color, dollars: dollars, opened: $opened) }
        }
    }

    @ViewBuilder private var results: some View {
        let events = life.events(crash: crash)
        notices
        if !life.setbacks.isEmpty { Sealed { BetsTable(life: life, store: store) } }
        if !life.stages.isEmpty { stages(events) }
        years(events)
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 20) {
                if life.steps.isEmpty {
                    Text("Add your date of birth under “What I do now” to see where you end up.").font(.title3)
                } else {
                    LifeAnswer(life: life, plan: plan, hasCrash: crash != nil, opened: $opened)
                }
                Sealed { decisions }
                if !life.steps.isEmpty { results }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
