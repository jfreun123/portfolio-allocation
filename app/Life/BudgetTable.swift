import SwiftUI

struct BudgetTable: View {
    let budget: Budget
    let creep: Int
    var showsTotals = true
    var header: AnyView?
    var retirement: BudgetRow?
    var addCost: ((String) -> Void)?
    var removeCost: ((String) -> Void)?
    let save: (BudgetRow, String) -> Void
    let open: (String) -> Void

    private var stage: Stage { budget.stage }
    private var old: Stage? { budget.old }
    private var compares: Bool { old != nil }

    private var columns: some View {
        GridRow {
            Text("Money in").font(.headline).gridColumnAlignment(.leading)
            if compares {
                Text("Before").gridColumnAlignment(.trailing)
                Text("")
            }
            Text("A month").padding(.trailing, 6).gridColumnAlignment(.trailing)
            if compares { Text("Change").gridColumnAlignment(.trailing) }
            Text("A year").padding(.trailing, 6).gridColumnAlignment(.trailing)
            Text("").gridColumnAlignment(.leading)
        }
        .font(.caption)
        .foregroundStyle(.secondary)
    }

    private func heading(_ title: Text) -> some View {
        GridRow {
            Color.clear.frame(width: 1, height: 16).overlay(alignment: .leading) {
                title.font(.headline).foregroundStyle(.secondary).fixedSize()
            }
        }
        .padding(.top, 10)
    }

    private var moneyOut: some View {
        heading(
            budget.isShared
                ? Text("Money out  ") + Text(Image(systemName: "person.2.fill")).foregroundStyle(Color.accentColor)
                    + Text(" shared by the two of you").foregroundStyle(Color.accentColor)
                : Text("Money out"))
            .help(budget.isShared ? "What the two of you spend together, not each" : "What you spend")
    }

    @ViewBuilder private func before(_ yearly: Int?, isShown: Bool) -> some View {
        if compares {
            Text(isShown ? LifeText.perMonth(yearly ?? 0) : "").foregroundStyle(.secondary)
            Image(systemName: "arrow.right").foregroundStyle(.secondary).opacity(isShown ? 1 : 0)
        }
    }

    @ViewBuilder private func change(_ yearly: Int, isGood: Bool) -> some View {
        if compares {
            Text(BudgetRow.isWorthShowing(yearly) ? (yearly > 0 ? "+" : "") + LifeText.perMonth(yearly) : "")
                .foregroundStyle(isGood ? Palette.good : Palette.critical)
        }
    }

    @ViewBuilder private func month(_ row: BudgetRow) -> some View {
        if row.owner != nil, !row.isTypedYearly {
            let isTyped = row.entry?.isTyped == true
            EditCell(
                text: isTyped ? LifeText.perMonth(row.now) : "",
                prompt: LifeText.perMonth(isTyped ? row.entry?.fallback ?? row.now : row.now), width: 88
            ) { save(row, $0) }
                .help(row.source.isEmpty ? "A month. Type to change it, or clear it to undo" : "A month. This changes “\(row.source)”, wherever it applies")
        } else {
            Text(LifeText.perMonth(row.now)).padding(.trailing, 6)
        }
    }

    @ViewBuilder private func year(_ row: BudgetRow) -> some View {
        if row.isTypedYearly {
            YearlyField(entry: row.entry) { save(row, $0) }
        } else {
            Text(LifeText.perYear(row.now)).foregroundStyle(.secondary).padding(.trailing, 6)
        }
    }

    private func line(_ row: BudgetRow) -> some View {
        GridRow {
            Text(row.title).lineLimit(1)
            before(row.before, isShown: row.isChanged)
            month(row)
            change(row.change, isGood: (row.change > 0) == row.isIncome)
            year(row)
            HStack(spacing: 0) {
                Text(row.note)
                if !row.source.isEmpty {
                    Button(row.source) { open(row.source.components(separatedBy: " + ").first ?? "") }
                        .buttonStyle(.plain)
                        .help("Set by this decision. Click to open it")
                }
                if row.isRemovable, let removeCost { RemoveButton(row.title) { removeCost(row.id) } }
            }
            .foregroundStyle(.tertiary)
        }
        .foregroundStyle(row.isChanged || old == nil ? .primary : .secondary)
        .frame(minHeight: 22)
    }

    private func total(_ title: String, _ now: Int, _ before: Int?, isGoodUp: Bool = true, isResult: Bool = false) -> some View {
        let moved = now - (before ?? now)
        let isMoved = BudgetRow.isWorthShowing(moved)
        return GridRow {
            Text(title)
            self.before(before, isShown: isMoved)
            Text(LifeText.perMonth(now)).padding(.trailing, 6)
            change(moved, isGood: (moved > 0) == isGoodUp)
            Text(LifeText.perYear(now)).padding(.trailing, 6)
        }
        .fontWeight(.semibold)
        .foregroundStyle(isResult ? (now < 0 ? Palette.critical : Palette.good) : .primary)
        .frame(minHeight: 22)
    }

    private var driftLine: some View {
        let isUp = budget.drift > 0
        return GridRow {
            Text(isUp ? "Spending creeps up" : "Inflation shrinks the mortgage")
            Text("")
            Text("")
            Text("")
            Text((isUp ? "+" : "") + LifeText.perMonth(budget.drift))
            Text("")
            Text(isUp ? "\(LifeText.percent(creep)) a year, already in the costs above" : "already in the costs above")
        }
        .foregroundStyle(.tertiary)
        .frame(minHeight: 22)
    }

    @ViewBuilder private var whatsLeft: some View {
        heading(Text("What's left"))
        total("Into investments", stage.left, old?.left)
        if let retirement {
            line(retirement).fontWeight(.semibold)
        } else {
            total("Into 401(k) plans", stage.contributed, old?.contributed)
        }
        total("Added to savings", stage.saved, old?.saved, isResult: true)
    }

    var body: some View {
        Grid(alignment: .trailing, horizontalSpacing: 12, verticalSpacing: 5) {
            if let header { header }
            columns
            ForEach(budget.income) { line($0) }
            if budget.income.count != 1 { total("Total in", stage.received, old?.received) }
            moneyOut
            ForEach(budget.costs) { line($0) }
            if let addCost {
                GridRow {
                    EditCell(text: "", prompt: "Add an expense", width: 150, alignment: .leading) { if !$0.isEmpty { addCost($0) } }
                }
            }
            if BudgetRow.isWorthShowing(budget.drift) { driftLine }
            if showsTotals {
                total("Total out", stage.spent, old?.spent, isGoodUp: false)
                whatsLeft
            }
        }
        .monospacedDigit()
        .environment(\.highlightsTyped, true)
    }
}
