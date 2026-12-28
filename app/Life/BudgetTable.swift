import SwiftUI

struct BudgetTable: View {
    let budget: Budget
    let creep: Int
    var inflation: Int?
    var showsTotals = true
    var canShorten = false
    var header: AnyView?
    var retirement: BudgetRow?
    var addCost: ((String) -> Void)?
    var moneyIn: AnyView?
    var moneyOut: AnyView?
    var remove: ((BudgetRow) -> Void)?
    var kids: DecisionEdit?
    let save: (BudgetRow, String) -> Void
    let open: (String) -> Void
    @State private var biggest: [String]?
    @Environment(\.isRoomy) private var isRoomy
    @AppStorage("showsBudgetDetails") private var showsDetails = false

    private var stage: Stage { budget.stage }
    private var old: Stage? { budget.old }
    private var compares: Bool { old != nil }
    private var checks: Bool { budget.check != .none }
    private var showsBars: Bool { !compares || isRoomy }
    private var largest: Int { budget.costs.map(\.now).max() ?? 0 }
    private var isShort: Bool { canShorten && !showsDetails }
    private var shown: (income: [BudgetRow], costs: [BudgetRow], rest: [BudgetRow]) {
        isShort ? budget.highlights(biggest ?? budget.biggest) : (budget.income, budget.costs, [])
    }

    private var columns: some View {
        GridRow {
            Text("Money in").font(.headline).gridColumnAlignment(.leading)
            if compares {
                Text("Before").gridColumnAlignment(.trailing).help("What it was the year before this starts")
                Text("")
            }
            Text("A month").padding(.trailing, 6).gridColumnAlignment(.trailing).help("Grey is the default. Blue is what you typed")
            if compares { Text("Change").gridColumnAlignment(.trailing) }
            Text("A year").padding(.trailing, 6).gridColumnAlignment(.trailing)
            if checks { Text(budget.check.heading).gridColumnAlignment(budget.check == .ynab ? .leading : .trailing).help(budget.check.help) }
            Text("").gridColumnAlignment(.leading)
            if showsBars { Text("").frame(maxWidth: .infinity) }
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

    private func settings(_ view: AnyView) -> some View {
        view.frame(maxWidth: .infinity, alignment: .leading).gridCellUnsizedAxes(.horizontal).padding(.vertical, 4)
    }

    private var moneyOutHeading: some View {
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

    @ViewBuilder private func change(_ yearly: Int, isGood: Bool, isShown: Bool) -> some View {
        if compares {
            let isSame = abs(yearly) < 600
            Text(!isShown ? "" : isSame ? "same" : (yearly > 0 ? "+" : "") + LifeText.perMonth(yearly))
                .foregroundStyle(isSame ? Color.secondary : isGood ? Palette.good : Palette.critical)
        }
    }

    @ViewBuilder private func check(_ amount: Int, _ base: Int?) -> some View {
        if checks {
            if let base { BudgetCheckCell(check: budget.check, amount: amount, base: base) } else { Text("") }
        }
    }

    @ViewBuilder private func month(_ row: BudgetRow) -> some View {
        if row.isBeforeTax {
            Text("")
        } else if row.owner != nil, !row.isTypedYearly {
            let isTyped = row.entry?.isTyped == true
            EditCell(
                text: isTyped ? LifeText.perMonth(row.price) : "",
                prompt: LifeText.perMonth(isTyped ? row.entry?.fallback ?? row.price : row.price), width: 88
            ) { save(row, $0) }
                .help(row.source.isEmpty ? (isTyped ? "Clear it to go back to the default, \(LifeText.perMonth(row.entry?.fallback ?? row.price)) a month" : "This is the default, a month. Type to change it") : "A month. This changes “\(row.source)”, wherever it applies")
        } else {
            Text(row.isLater ? "–" : LifeText.perMonth(row.now)).padding(.trailing, 6)
        }
    }

    @ViewBuilder private func year(_ row: BudgetRow) -> some View {
        if row.isTypedYearly {
            YearlyField(entry: row.entry) { save(row, $0) }
        } else {
            Text(row.isLater ? "–" : LifeText.perYear(row.now)).foregroundStyle(.secondary).padding(.trailing, 6).help(row.math)
        }
    }

    private func line(_ row: BudgetRow) -> some View {
        GridRow {
            if row.detail.isEmpty {
                Text(row.title).lineLimit(1).help(row.math)
            } else {
                InfoLabel(title: row.title, detail: row.detail)
            }
            before(row.before, isShown: row.isChanged)
            month(row)
            change(row.change, isGood: (row.change > 0) == row.isIncome, isShown: row.isChanged)
            year(row)
            check(row.compared ?? row.now, row.base)
            HStack(spacing: 0) {
                Text(row.note).lineLimit(1).fixedSize()
                if row.isKidCost, let kids { KidCostControls(edit: kids, row: row) }
                if !row.source.isEmpty {
                    Button(row.source) { open(row.source.components(separatedBy: " + ").first ?? "") }
                        .buttonStyle(.plain)
                        .help("Set by this decision. Click to open it")
                }
                if row.isRemovable, let remove {
                    RemoveButton(row.title) { remove(row) }.padding(.leading, row.note.isEmpty ? 0 : 8)
                }
            }
            .foregroundStyle(.tertiary)
            if showsBars, budget.costs.contains(where: { $0.id == row.id }) { AmountBar(amount: row.now, largest: largest, color: .accentColor.opacity(0.45)).help("\(LifeText.perYear(row.now)) a year") }
        }
        .foregroundStyle(row.isChanged || old == nil ? .primary : .secondary)
        .frame(minHeight: 22)
        .anchored("budget:" + row.id)
    }

    private func others(_ rows: [BudgetRow]) -> some View {
        let now = rows.reduce(0) { $0 + $1.now }
        let past = compares ? rows.reduce(0) { $0 + ($1.before ?? $1.now) } : nil
        let moved = now - (past ?? now)
        return GridRow {
            Text("\(rows.count) other \(rows.count == 1 ? "cost" : "costs")")
            before(past, isShown: BudgetRow.isWorthShowing(moved))
            Text(LifeText.perMonth(now)).padding(.trailing, 6)
            change(moved, isGood: moved < 0, isShown: BudgetRow.isWorthShowing(moved))
            Text(LifeText.perYear(now)).padding(.trailing, 6)
            check(rows.filter { $0.base != nil }.reduce(0) { $0 + ($1.compared ?? $1.now) }, rows.reduce(0) { $0 + ($1.base ?? 0) })
        }
        .foregroundStyle(.secondary)
        .frame(minHeight: 22)
        .help(rows.map(\.title).joined(separator: ", "))
    }

    private func total(_ title: String, _ now: Int, _ before: Int?, isGoodUp: Bool = true, isResult: Bool = false, base: Int? = nil, note: String = "") -> some View {
        let moved = now - (before ?? now)
        let isMoved = BudgetRow.isWorthShowing(moved)
        return GridRow {
            Text(title)
            self.before(before, isShown: isMoved)
            Text(LifeText.perMonth(now)).padding(.trailing, 6)
            change(moved, isGood: (moved > 0) == isGoodUp, isShown: isMoved)
            Text(LifeText.perYear(now)).padding(.trailing, 6)
            check(now, base)
            Text(note).fontWeight(.regular).foregroundStyle(.secondary).lineLimit(1).fixedSize()
        }
        .fontWeight(.semibold)
        .foregroundStyle(isResult ? (now < 0 ? Palette.critical : Palette.good) : .primary)
        .frame(minHeight: 22)
    }

    private var rates: String {
        let creeps = LifeText.percent(creep) + " a year"
        if let inflation { return LifeText.percent(inflation) + " inflation, " + LifeText.percent(creep) + " creep" }
        return budget.drift > 0 ? creeps : ""
    }

    private var driftLine: some View {
        let isUp = budget.drift > 0
        return GridRow {
            Text(inflation != nil ? "Prices and creep" : isUp ? "Spending creeps up" : "Inflation shrinks the mortgage")
            Text("")
            Text("")
            Text("")
            Text((isUp ? "+" : "") + LifeText.perMonth(budget.drift))
            Text("")
            if checks { Text("") }
            Text((rates.isEmpty ? "" : rates + ", ") + "counted above").lineLimit(1).fixedSize()
        }
        .foregroundStyle(.tertiary)
        .frame(minHeight: 22)
    }

    @ViewBuilder private var whatsLeft: some View {
        if !isShort {
            heading(Text("What's left"))
            total("Into investments", stage.left, old?.left)
        }
        if let retirement { line(retirement).fontWeight(retirement.isPart ? .regular : .semibold) }
        if !isShort, retirement?.isPart ?? true {
            total("Into 401(k) plans", stage.contributed, old?.contributed)
        }
        total("Added to savings", stage.saved, old?.saved, isResult: true)
        if canShorten {
            GridRow {
                Button(showsDetails ? "Show less" : "Show details") { showsDetails.toggle() }
                    .buttonStyle(.link)
                    .help(showsDetails ? "Only the biggest changes" : "Every line of the budget, and where the rest goes")
            }
            .padding(.top, 6)
        }
    }

    var body: some View {
        Grid(alignment: .trailing, horizontalSpacing: 12, verticalSpacing: 5) {
            if let header { header }
            columns
            if let moneyIn { settings(moneyIn) }
            ForEach(shown.income) { line($0) }
            if shown.income.filter({ !$0.isBeforeTax }).count != 1 { total("Total in", stage.received, old?.received) }
            moneyOutHeading
            if let moneyOut { settings(moneyOut) }
            ForEach(shown.costs) { line($0) }
            if !shown.rest.isEmpty { others(shown.rest) }
            if let addCost {
                GridRow {
                    EditCell(text: "", prompt: "Add an expense", width: 150, alignment: .leading) { if !$0.isEmpty { addCost($0) } }
                }
            }
            if !isShort, BudgetRow.isWorthShowing(budget.drift) { driftLine }
            if showsTotals {
                total("Total out", stage.spent, old?.spent, isGoodUp: false, base: budget.base, note: budget.perPerson)
                whatsLeft
            } else if let retirement {
                heading(Text("What's left"))
                line(retirement)
            }
        }
        .onAppear { biggest = budget.biggest }
        .onChange(of: stage.firstAge) { biggest = budget.biggest }
        .monospacedDigit()
        .environment(\.highlightsTyped, true)
    }
}
