struct BudgetRow: Identifiable {
    enum Owner: Equatable {
        case base
        case decision(String)
    }

    let id: String
    var title: String
    var before: Int?
    var now: Int
    var source = ""
    var note = ""
    var detail = ""
    var math = ""
    var isIncome = false
    var isDrift = false
    var isTypedYearly = false
    var isRemovable = false
    var isLater = false
    var isBeforeTax = false
    var isPart = false
    var alwaysCompares = false
    var base: Int?
    var compared: Int?
    var entry: LifeValue?
    var owner: Owner?

    var change: Int { isDrift ? 0 : now - (before ?? now) }
    var isChanged: Bool { alwaysCompares || BudgetRow.isWorthShowing(change) }
    var price: Int { isLater ? entry?.value ?? 0 : now }
    var isKidCost: Bool { LifeItem.kids.contains(id) && owner != nil }

    static func isWorthShowing(_ yearly: Int) -> Bool { abs(yearly) >= 1200 }
}

struct Budget {
    let stage: Stage
    let old: Stage?
    let income: [BudgetRow]
    let costs: [BudgetRow]
    let isShared: Bool
    var check = BudgetCheck.none
    var base = 0

    var perPerson: String {
        isShared && check == .now && !costs.contains { LifeItem.kids.contains($0.id) && $0.now > 0 } ? BudgetCheck.each(stage.spent, base) : ""
    }

    private static let mostHighlights = 6
    private static let bigChange = 120_000

    private func weight(_ row: BudgetRow) -> Int { abs(old == nil ? row.now : row.change) }

    var biggest: [String] {
        costs.filter { weight($0) >= Budget.bigChange }.sorted { weight($0) > weight($1) }.prefix(Budget.mostHighlights).map(\.id)
    }

    func highlights(_ biggest: [String]) -> (income: [BudgetRow], costs: [BudgetRow], rest: [BudgetRow]) {
        let rest = costs.filter { !biggest.contains($0.id) }
        return (old == nil ? income : income.filter(\.isChanged), rest.count < 2 ? costs : costs.filter { biggest.contains($0.id) }, rest.count < 2 ? [] : rest)
    }

    var drift: Int { costs.filter(\.isDrift).reduce(0) { $0 + $1.now - ($1.before ?? $1.now) } }
}

extension Budget {
    static func today(_ life: Life, contents: [String: String] = [:]) -> Budget {
        let pay = life.value("pay") ?? 0
        let stage = Stage(
            firstAge: life.firstAge, lastAge: life.firstAge, ownPay: pay, partnerPay: 0, contributed: life.value("retirement") ?? 0,
            budget: life.expenses.map { BudgetLine(item: $0.item, amount: $0.value, source: "") }, income: [])
        let job = BudgetRow(id: "pay", title: "Your job, after tax", now: pay, isIncome: true, isTypedYearly: true, entry: life.entry("pay"), owner: .base)
        let costs = life.expenses.map {
            let title = LifeItem.title($0.item)
            let inside = contents[title].map { "A month, when last filled in from YNAB:\n\n" + $0.replacingOccurrences(of: ", ", with: "\n") }
            return BudgetRow(id: $0.item, title: title, now: $0.value, detail: inside ?? "", isRemovable: true, base: contents[title] == nil ? 0 : $0.fallback, entry: $0, owner: .base)
        }
        return Budget(
            stage: stage, old: nil, income: [job], costs: costs, isShared: false, check: contents.isEmpty ? .none : .ynab,
            base: costs.reduce(0) { $0 + ($1.base ?? 0) })
    }

    static func at(_ stage: Stage, after old: Stage?, in life: Life, dollars: Dollars = .today) -> Budget {
        let costs = items(stage, old, life).map { cost($0, stage, old, life) }.filter { $0.now != 0 || ($0.before ?? 0) != 0 }
        let budget = Budget(
            stage: stage, old: old, income: income(stage, old), costs: compared(explained(costs, stage, life), life), isShared: life.isMarried(at: stage.firstAge),
            check: .now, base: life.spentNow)
        return dollars == .today ? budget : budget.priced(in: dollars, life)
    }

    var readOnly: Budget {
        let locked = { (row: BudgetRow) in
            var row = row
            row.owner = nil
            return row
        }
        return Budget(stage: stage, old: old, income: income.map(locked), costs: costs.map(locked), isShared: isShared, check: check, base: base)
    }

    private func priced(in dollars: Dollars, _ life: Life) -> Budget {
        let level = life.priceLevel(at: stage.firstAge)
        let oldLevel = old.map { life.priceLevel(at: $0.firstAge) } ?? level
        let price = { (row: BudgetRow) in
            var row = row
            row.now = dollars.of(row.now, level)
            row.before = row.before.map { dollars.of($0, oldLevel) }
            row.base = row.base.map { dollars.of($0, level) }
            row.compared = row.compared.map { dollars.of($0, level) }
            row.owner = nil
            return row
        }
        return Budget(
            stage: stage.priced(in: dollars, level), old: old?.priced(in: dollars, oldLevel), income: income.map(price), costs: costs.map(price),
            isShared: isShared, check: check, base: dollars.of(base, level))
    }

    private static func compared(_ costs: [BudgetRow], _ life: Life) -> [BudgetRow] {
        let mortgage = costs.first { $0.id == "mortgage" }?.now ?? 0
        return costs.map { row in
            var row = row
            guard row.id != "mortgage", !row.isLater else { return row }
            row.base = LifeItem.isExpense(row.id) ? life.value(row.id) ?? 0 : 0
            if "set:" + row.id == LifeItem.rent, mortgage > 0 {
                row.compared = row.now + mortgage
                row.note = [row.note, "with the mortgage"].filter { !$0.isEmpty }.joined(separator: ", ")
            }
            return row
        }
    }

    private static func explained(_ costs: [BudgetRow], _ stage: Stage, _ life: Life) -> [BudgetRow] {
        costs.map { row in
            guard let line = stage.budget.first(where: { $0.item == row.id }) else { return row }
            var row = row
            row.math = life.math(row.id, line.amount, line.source, at: stage.firstAge)
            return row
        }
    }

    static func from(_ decision: Decision, in life: Life) -> Budget? {
        let age = life.start(decision)
        guard let stage = life.stage(at: age) ?? life.stages.last else { return nil }
        let old = life.stage(at: age - 1)
        let added = decision.effects.filter { isCost($0, at: age) }.map { LifeItem.target($0.item) }
        let costs = items(stage, old, life, adding: added)
            .map { editable(cost($0, stage, old, life), decision, life) }
            .filter { $0.owner != nil || $0.now != 0 || ($0.before ?? 0) != 0 }
        return Budget(
            stage: stage, old: old, income: income(stage, old, from: decision, in: life), costs: compared(explained(costs, stage, life), life),
            isShared: decision.isMarriage || life.isMarried(at: age), check: .now, base: life.spentNow)
    }

    private static func isCost(_ effect: LifeValue, at age: Int) -> Bool {
        switch effect.item {
        case "health_until_65": return age < 65
        case "partner_costs": return effect.value != 0
        default: return effect.item.hasPrefix("set:expense:") || LifeItem.kids.contains(effect.item)
        }
    }

    func retirement(from decision: Decision) -> BudgetRow? {
        guard let entry = decision.effect("set:retirement"), entry.value != 0 || entry.isTyped else { return nil }
        let isWhole = !decision.counts || !BudgetRow.isWorthShowing(stage.contributed - entry.value)
        return BudgetRow(
            id: "retirement", title: isWhole ? "Into 401(k) plans" : "Your 401(k)", before: isWhole ? old?.contributed : nil, now: entry.value,
            note: isWhole ? "" : "part of the next line", isIncome: true, isTypedYearly: true, isRemovable: true, isPart: !isWhole, entry: entry,
            owner: .decision(decision.name))
    }

    private static func items(_ stage: Stage, _ old: Stage?, _ life: Life, adding added: [String] = []) -> [String] {
        let listed = (stage.budget + (old?.budget ?? [])).map(\.item)
        var found: [String] = []
        for item in life.expenses.map(\.item) + added + listed where !found.contains(item) { found.append(item) }
        let kids = LifeItem.kids.filter(found.contains)
        guard !kids.isEmpty, let place = found.firstIndex(of: LifeItem.education) else { return found }
        found.removeAll(where: kids.contains)
        let isUsed = (stage.budget + (old?.budget ?? [])).contains { $0.item == LifeItem.education && $0.amount != 0 }
        found.replaceSubrange(place...place, with: isUsed ? [LifeItem.education] + kids : kids)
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
        if let setter, let effect = setter.effect("set:" + item), abs(effect.value - row.now) < 100 {
            row.entry = effect
            row.owner = .decision(setter.name)
        } else if old == nil, let entry = life.entry(item) {
            row.entry = entry
            row.owner = .base
        }
        return row
    }

    private static func editable(_ row: BudgetRow, _ decision: Decision, _ life: Life) -> BudgetRow {
        if LifeItem.kids.contains(row.id), let price = decision.effect(row.id) { return kidCost(row, price, decision, life) }
        guard LifeItem.isExpense(row.id) else { return ownCost(row, decision) }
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
            row.isDrift = !effect.isTyped && isOnlyCreep(effect, life)
            row.alwaysCompares = effect.isTyped && effect.before != nil
            row.note = note(decision, item, life)
            row.entry = effect
        } else {
            row.entry = LifeValue(item: item, value: row.now, fallback: row.now, isTyped: false, before: nil)
        }
        return row
    }

    private static func isOnlyCreep(_ effect: LifeValue, _ life: Life) -> Bool {
        guard let before = effect.before, before > 0 else { return false }
        let crept = Double(before) * (1 + Double(life.value("creep") ?? 0) / 10_000)
        return abs(Double(effect.value) - crept) < 100
    }

    private static func ownCost(_ row: BudgetRow, _ decision: Decision) -> BudgetRow {
        var row = row
        if row.source == decision.name { row.source = "" }
        guard let entry = decision.effect(row.id) else { return row }
        row.now = decision.counts ? row.now : entry.value
        row.isDrift = false
        row.isRemovable = true
        row.note = row.id == "health_until_65" ? "until 65, when Medicare starts" : "for life"
        row.entry = entry
        row.owner = .decision(decision.name)
        return row
    }

    private static func kidCost(_ row: BudgetRow, _ price: LifeValue, _ decision: Decision, _ life: Life) -> BudgetRow {
        let ages = life.kidCostAges(row.id, decision)
        var row = row
        row.isLater = ages.lowerBound > life.start(decision)
        row.now = row.isLater ? 0 : price.value
        row.source = ""
        row.isDrift = false
        row.isTypedYearly = LifeItem.isTypedYearly(row.id)
        row.isRemovable = true
        row.entry = price
        row.owner = .decision(decision.name)
        row.note = row.isLater ? "from \(ages.lowerBound) to \(ages.upperBound)" : "until \(ages.upperBound)"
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
        let known = ["pay", "partner_pay", "tax_saved", "interest_saved", "benefit", "partner_benefit", "pension"].map { ($0, nil as String?) }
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

    private static func income(_ stage: Stage, _ old: Stage?, from decision: Decision, in life: Life) -> [BudgetRow] {
        let isBenefit = decision.kind == DecisionKind.benefits
        let extra = isBenefit ? "benefit" : "extra" + decision.name
        var rows = income(stage, old)
        func edit(_ item: String, _ id: String, _ title: String, isYearly: Bool = false) {
            guard let entry = decision.effect(item) else { return }
            if !rows.contains(where: { $0.id == id }) {
                rows.append(BudgetRow(id: id, title: title, before: old == nil ? nil : 0, now: entry.value, isIncome: true))
            }
            for index in rows.indices where rows[index].id == id {
                rows[index].now = decision.counts ? rows[index].now : entry.value
                rows[index].entry = entry
                rows[index].owner = .decision(decision.name)
                rows[index].isTypedYearly = isYearly
                rows[index].isRemovable = !isBenefit
            }
        }
        edit("set:pay", "pay", "Your job", isYearly: true)
        edit("add:pay", extra, isBenefit ? "Your Social Security" : decision.name)
        if life.path.contains(where: { $0.partner != nil }) { edit("partner_benefit", "partner_benefit", "Partner's Social Security") }
        for index in rows.indices where rows[index].source == decision.name { rows[index].source = "" }
        for (total, id) in [(ownTotal(decision, life), "pay"), (partnerTotal(decision), "partner_pay")] {
            guard let total else { continue }
            let place = rows.firstIndex { $0.id == id }
            if let place { rows[place].title += ", after tax" }
            rows.insert(total, at: place ?? rows.endIndex)
        }
        return rows
    }

    private static func ownTotal(_ decision: Decision, _ life: Life) -> BudgetRow? {
        guard let pay = decision.pay else { return nil }
        let entry = decision.effect("comp") ?? LifeValue(item: "comp", value: pay.total, fallback: pay.total, isTyped: false, before: nil)
        let before = LifeText.written(entry.before ?? life.value("comp"), .dollars)
        return BudgetRow(
            id: "comp", title: "Your total pay", now: entry.value, note: "before tax, was \(before)", detail: "Before tax, bonus included.\n\n" + pay.breakdown,
            isIncome: true, isTypedYearly: true, isBeforeTax: true, entry: entry, owner: .decision(decision.name))
    }

    private static func partnerTotal(_ decision: Decision) -> BudgetRow? {
        guard let entry = decision.effect(decision.isMarriage ? "partner_comp" : "partner_pay") else { return nil }
        let saved = decision.partner?.saved ?? 0
        let detail = "Before tax, bonus included.\n\nFiling taxes together usually costs less than filing apart, most of all when one of you earns much more. It has its own line."
            + (saved > 0 ? "\n\nAnother \(LifeText.perYear(saved)) a year goes into their 401(k)." : "")
        return BudgetRow(
            id: "partner_total", title: "Partner's total pay", now: entry.value, note: "before tax", detail: detail,
            isIncome: true, isTypedYearly: true, isBeforeTax: true, entry: entry, owner: .decision(decision.name))
    }

    private static func incomeTitle(_ line: BudgetLine) -> String {
        switch line.item {
        case "pay": return "Your job"
        case "partner_pay": return "Partner's job"
        case "benefit": return "Your Social Security"
        case "partner_benefit": return "Partner's Social Security"
        case "pension": return "Your pension, after tax"
        case "interest_saved": return "Mortgage tax break"
        default: return line.amount < 0 ? "Extra tax, filing together" : "Tax saved, filing together"
        }
    }
}

extension Life {
    var spentNow: Int { expenses.reduce(0) { $0 + $1.value } }
}

extension Decision {
    func keepsCost(_ row: BudgetRow, _ entered: String) -> Bool {
        guard !hasUsualCost("set:" + row.id), let typed = Double(LifeText.yearly(fromMonthly: entered)) else { return false }
        let carried = [row.entry?.fallback, row.before].compactMap { $0 }.map(LifeText.perMonth)
        return carried.contains(LifeText.perMonth(Int((typed * 100).rounded())))
    }

    func hasUsualCost(_ item: String) -> Bool {
        if [DecisionKind.marry, DecisionKind.kids, DecisionKind.retire].contains(kind) { return true }
        return item == LifeItem.rent && (kind == DecisionKind.rent || value("asset_price") != nil)
    }
}
