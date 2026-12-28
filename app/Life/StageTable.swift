import SwiftUI

struct StageTable: View {
    let stages: [Stage]
    let events: [Int: String]
    let inflation: Int
    let ticked: [String]
    let thanNow: [String]
    @Binding var dollars: Dollars
    let detail: (Int) -> AnyView
    @State private var shown = Main.value(after: "--stage").flatMap(Int.init)

    private func heading(_ title: String, _ help: String, width: CGFloat = 92) -> some View {
        Text(title).frame(minWidth: width, maxWidth: .infinity, alignment: .trailing).help(help)
    }

    private func year(_ cents: Int, width: CGFloat = 92) -> some View {
        Text(cents == 0 ? "–" : Format.dollars(cents / 100 * 100))
            .foregroundStyle(cents < 0 ? Palette.critical : cents == 0 ? .secondary : .primary)
            .frame(minWidth: width, maxWidth: .infinity, alignment: .trailing)
    }

    private func before(_ index: Int) -> [String: Int] {
        guard index > 0 else { return [:] }
        return Dictionary(stages[index - 1].budget.map { ($0.item, $0.amount) }, uniquingKeysWith: +)
    }

    private func reason(_ index: Int) -> String {
        let stage = stages[index]
        if let event = events[stage.firstAge] { return event }
        guard index > 0 else { return "Today" }
        let old = before(index)
        let now = Dictionary(stage.budget.map { ($0.item, $0.amount) }, uniquingKeysWith: +)
        let moved = Set(old.keys).union(now.keys).map { ($0, (now[$0] ?? 0) - (old[$0] ?? 0)) }.max { abs($0.1) < abs($1.1) }
        let raise = stage.received - stages[index - 1].received
        guard let moved, abs(moved.1) > abs(raise) else { return raise > 0 ? "Pay goes up" : raise < 0 ? "Pay goes down" : "Small changes" }
        return "\(LifeItem.title(moved.0)) \(moved.1 > 0 ? "goes up" : "goes down")"
    }

    private func row(_ index: Int) -> some View {
        let stage = stages[index]
        let isOpen = shown == stage.firstAge
        return Button { shown = isOpen ? nil : stage.firstAge } label: {
            HStack(spacing: 12) {
                Image(systemName: isOpen ? "chevron.down" : "chevron.right").foregroundStyle(.secondary).frame(width: 12)
                Text(stage.firstAge == stage.lastAge ? "\(stage.firstAge)" : "\(stage.firstAge) to \(stage.lastAge)").frame(width: 70, alignment: .leading)
                year(stage.received)
                year(stage.spent)
                Text(thanNow[index]).foregroundStyle(.secondary).frame(minWidth: 64, maxWidth: .infinity, alignment: .trailing)
                year(stage.contributed)
                year(stage.saved, width: 118).fontWeight(.medium)
                change(index)
                Text(reason(index)).foregroundStyle(.secondary).lineLimit(1).padding(.leading, 20).frame(width: 330, alignment: .leading)
            }
            .frame(height: 28)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .help(isOpen ? "Hide this budget" : "Show every cost in this budget")
    }

    private func change(_ index: Int) -> some View {
        let moved = index == 0 ? 0 : stages[index].saved - stages[index - 1].saved
        return Text(abs(moved) < 100_000 ? "" : (moved > 0 ? "+" : "") + Format.dollars(moved / 100 * 100))
            .foregroundStyle(moved < 0 ? Palette.critical : Palette.good)
            .frame(minWidth: 92, maxWidth: .infinity, alignment: .trailing)
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                Text("Your budget at each stage").font(.title2).fontWeight(.semibold)
                PlanTag(isTicked: !ticked.isEmpty)
                Text("a year, \(dollars == .today ? "in today's money" : "in actual dollars"), as each stage begins").foregroundStyle(.secondary)
                Spacer()
                DollarsPicker(inflation: inflation, dollars: $dollars)
            }
            TickedLine(ticked: ticked).padding(.top, 8)
            HStack(spacing: 12) {
                Text("").frame(width: 12)
                Text("Age").frame(width: 70, alignment: .leading)
                heading("Money in", "Everything you bring in after tax, both of you once you're married. Click a row to see where it comes from")
                heading("Money out", "Housing and everything else you spend. Click a row to see each cost")
                heading("Than now", BudgetCheck.now.help, width: 64)
                heading("401(k) plans", "What you and your companies put in")
                heading("Added to savings", "Money in less money out, plus the 401(k). Below zero, it comes out of your savings", width: 118)
                heading("Change", "How much more or less you save than in the stage before")
                Text("What changes").padding(.leading, 20).frame(width: 330, alignment: .leading)
            }
            .font(.callout)
            .foregroundStyle(.secondary)
            .padding(.top, 12)
            .padding(.bottom, 6)
            Divider()
            ForEach(Array(stages.indices), id: \.self) { index in
                row(index)
                if shown == stages[index].firstAge {
                    detail(index)
                        .padding(14)
                        .background(RoundedRectangle(cornerRadius: 8).fill(Color.secondary.opacity(0.08)))
                        .padding(.leading, 24)
                        .padding(.vertical, 6)
                }
            }
        }
        .monospacedDigit()
    }
}
