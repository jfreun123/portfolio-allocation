import SwiftUI

struct LifeScreen: View {
    let life: Life
    let scrolls: Bool
    @EnvironmentObject private var store: Store
    @Environment(\.colorScheme) private var colorScheme
    @State private var opened: String
    @State private var showsBudget: Bool
    @State private var showsYnab = false
    @State private var isWide = true
    @State private var isRoomy = false

    private static let widthForColumns: CGFloat = 1144
    private static let widthForBars: CGFloat = 1480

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
                if let warning = edit?.decision.warning, !warning.isEmpty {
                    WarningLine(text: warning).lineLimit(2).minimumScaleFactor(0.8).help(warning)
                }
                Spacer(minLength: 0)
                if let edit {
                    DecisionControls(edit: edit, opened: $opened)
                } else if opened != Life.expected {
                    Button("Fill in from YNAB…") { showsYnab = true }
                        .help("Replace these expenses with what you really spent over the last 12 months")
                        .sheet(isPresented: $showsYnab) { YnabSheet(life: life) }
                }
            }
            .frame(height: 46)
            .anchored("panel")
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
            .environment(\.isRoomy, isRoomy)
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

    private func measure(_ width: CGFloat) {
        isWide = width >= LifeScreen.widthForColumns
        isRoomy = width >= LifeScreen.widthForBars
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
                    .onAppear { measure(space.size.width) }
                    .onChange(of: space.size.width) { measure(space.size.width) }
            }
        }
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 20) {
                if life.steps.isEmpty {
                    Text("Add your date of birth under “\(Life.expectedTitle)” to see where you end up.").font(.title3)
                } else {
                    LifeAnswer(life: life, plan: plan)
                }
                Sealed { decisions }
                if !life.steps.isEmpty { LifeResults(life: life, shown: life, ticked: [], open: { opened = $0 }) }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
