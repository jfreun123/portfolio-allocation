struct BudgetRow: Identifiable {
    enum Owner: Equatable {
        case base
        case decision(String)
    }

    let id: String
    let title: String
    var before: Int?
    var now: Int
    var source = ""
    var note = ""
    var isIncome = false
    var isDrift = false
    var isTypedYearly = false
    var isRemovable = false
    var entry: LifeValue?
    var owner: Owner?

    var change: Int { isDrift ? 0 : now - (before ?? now) }
    var isChanged: Bool { BudgetRow.isWorthShowing(change) }

    static func isWorthShowing(_ yearly: Int) -> Bool { abs(yearly) >= 1200 }
}

struct Budget {
    let stage: Stage
    let old: Stage?
    let income: [BudgetRow]
    let costs: [BudgetRow]
    let isShared: Bool

    var drift: Int { costs.filter(\.isDrift).reduce(0) { $0 + $1.now - ($1.before ?? $1.now) } }
}

extension Budget {
    static func today(_ life: Life) -> Budget {
        let pay = life.value("pay") ?? 0
        let stage = Stage(
            firstAge: life.firstAge, lastAge: life.firstAge, ownPay: pay, partnerPay: 0, contributed: life.value("retirement") ?? 0,
            budget: life.expenses.map { BudgetLine(item: $0.item, amount: $0.value, source: "") }, income: [])
        let job = BudgetRow(id: "pay", title: "Your job, after tax", now: pay, isIncome: true, isTypedYearly: true, entry: life.entry("pay"), owner: .base)
        let costs = life.expenses.map {
            BudgetRow(id: $0.item, title: LifeItem.title($0.item), now: $0.value, isRemovable: true, entry: $0, owner: .base)
        }
        return Budget(stage: stage, old: nil, income: [job], costs: costs, isShared: false)
    }

    static func at(_ stage: Stage, after old: Stage?, in life: Life) -> Budget {
        let costs = items(stage, old, life).map { cost($0, stage, old, life) }.filter { $0.now != 0 || ($0.before ?? 0) != 0 }
        return Budget(stage: stage, old: old, income: income(stage, old), costs: costs, isShared: life.isMarried(at: stage.firstAge))
    }

    static func from(_ decision: Decision, in life: Life) -> Budget? {
        let age = life.start(decision)
        guard let stage = life.stage(at: age) else { return nil }
        let old = life.stage(at: age - 1)
        let added = decision.effects.map(\.item).filter { $0.hasPrefix("set:expense:") }.map(LifeItem.target)
        let costs = items(stage, old, life, adding: added)
            .map { editable(cost($0, stage, old, life), decision, life) }
            .filter { $0.owner != nil || $0.now != 0 || ($0.before ?? 0) != 0 }
        return Budget(
            stage: stage, old: old, income: income(stage, old), costs: costs, isShared: decision.isMarriage || life.isMarried(at: age))
    }

    private static func items(_ stage: Stage, _ old: Stage?, _ life: Life, adding added: [String] = []) -> [String] {
        let listed = (stage.budget + (old?.budget ?? [])).map(\.item)
        var found: [String] = []
        for item in life.expenses.map(\.item) + added + listed where !found.contains(item) { found.append(item) }
        return found
    }

    private static func cost(_ item: String, _ stage: Stage, _ old: Stage?, _ life: Life) -> BudgetRow {
        let line = stage.budget.first { $0.item == item }
        let past = old?.budget.first { $0.item == item }
        let setter = life.decisions.first { $0.name == line?.source }
        let isHome = "set:" + item == LifeItem.rent && setter?.value("asset_price") != nil
        var row = BudgetRow(
            id: item, title: isHome ? "Home taxes and fees" : LifeItem.title(item), before: old == nil ? nil : past?.amount ?? 0,
            now: line?.amount ?? 0, source: line?.source ?? "",
            isDrift: (LifeItem.isExpense(item) || item == "mortgage") && line != nil && past?.source == line?.source)
        guard LifeItem.isExpense(item) else { return row }
        if let setter, let effect = setter.effect("set:" + item), !BudgetRow.isWorthShowing(effect.value - row.now) {
            row.entry = effect
            row.owner = .decision(setter.name)
        } else if old == nil, let entry = life.entry(item) {
            row.entry = entry
            row.owner = .base
        }
        return row
    }

    private static func editable(_ row: BudgetRow, _ decision: Decision, _ life: Life) -> BudgetRow {
        guard LifeItem.isExpense(row.id) else { return row }
        let item = "set:" + row.id
        var row = row
        row.source = ""
        row.entry = nil
        row.owner = nil
        if item == LifeItem.rent, alreadyOwns(decision, life) {
            row.note = "you own"
            return row
        }
        row.owner = .decision(decision.name)
        if let effect = decision.effect(item) {
            row.now = effect.value
            row.before = effect.before
            row.isDrift = false
            row.note = note(decision, item, life)
            row.entry = effect
        } else {
            row.entry = LifeValue(item: item, value: row.now, fallback: row.now, isTyped: false, before: nil)
        }
        return row
    }

    private static func alreadyOwns(_ decision: Decision, _ life: Life) -> Bool {
        life.path.contains { $0.name != decision.name && $0.ownsHome && life.start($0) <= life.start(decision) && life.end($0) == nil }
    }

    private static func note(_ decision: Decision, _ item: String, _ life: Life) -> String {
        let age = life.start(decision)
        if item == LifeItem.rent, decision.value("asset_price") == nil {
            let bought = life.path.filter(\.ownsHome).map(life.start).min()
            if let bought, bought > age, bought < life.end(decision) ?? .max { return "until you buy at \(bought)" }
        }
        if decision.kind == DecisionKind.retire {
            let grown = life.path.filter { $0.kind == DecisionKind.kids && $0.effect(item) != nil }.compactMap(life.end).max()
            if let grown, grown > age { return "from \(grown), after the kids" }
        }
        return ""
    }

    private static func income(_ stage: Stage, _ old: Stage?) -> [BudgetRow] {
        let all = stage.income + (old?.income ?? [])
        let extras = Set(all.filter { $0.item == "extra" }.map(\.source)).sorted()
        let known = ["pay", "partner_pay", "tax_saved", "benefit", "partner_benefit"].map { ($0, nil as String?) }
        return (known + extras.map { ("extra", $0) }).compactMap { item, source in
            let matches = { (line: BudgetLine) in line.item == item && (source == nil || line.source == source) }
            let now = stage.income.first(where: matches)
            let past = old?.income.first(where: matches)
            guard let either = now ?? past else { return nil }
            return BudgetRow(
                id: item + (source ?? ""), title: source ?? incomeTitle(either), before: old == nil ? nil : past?.amount ?? 0,
                now: now?.amount ?? 0, source: item == "tax_saved" ? "" : now?.source ?? "", isIncome: true)
        }
    }

    private static func incomeTitle(_ line: BudgetLine) -> String {
        switch line.item {
        case "pay": return "Your job"
        case "partner_pay": return "Partner's job"
        case "benefit": return "Your Social Security"
        case "partner_benefit": return "Partner's Social Security"
        default: return line.amount < 0 ? "Extra tax, filing together" : "Tax saved, filing together"
        }
    }
}

extension Decision {
    func hasUsualCost(_ item: String) -> Bool {
        if [DecisionKind.marry, DecisionKind.kids, DecisionKind.retire].contains(kind) { return true }
        return item == LifeItem.rent && (kind == DecisionKind.rent || value("asset_price") != nil)
    }
}
