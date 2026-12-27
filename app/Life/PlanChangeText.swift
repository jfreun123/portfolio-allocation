extension PlanChange {
    private static let titles = [
        "from_age": "starts at", "comp": "total pay", "leave": "leave behind", "asset_price": "price", "asset_down": "down payment", "asset_rate": "mortgage rate",
        "asset_growth": "price growth", "asset_help": "help from family", "asset_sold": "sold at", "pension": "pension", "pay_steps": "raises with experience",
        "partner_comp": "partner's pay", "partner_pay": "partner's pay", "partner_until": "partner stops at", "partner_savings": "partner brings",
        "partner_benefit": "partner's Social Security", "benefit_cut": "benefit cut", "spending": "spending kept", "one_off": "one-time amount", "market_drop": "market fall",
        "kids_count": "how many", "kids_apart": "years apart", "from_savings": "starts once saved",
        "raise": "Inflation", "creep": "Lifestyle creep", "own_401k": "Your 401(k) share", "match_401k": "Company 401(k) match", "tax_drag": "Tax on growth",
        "withdraw_tax": "Tax on 401(k) withdrawals", "start": "Savings to start with", "end_age": "Plan until", "current_age": "Age now", "married": "Already married",
    ]
    private static let ages: Set = ["from_age", "asset_sold", "partner_until", "kids_count", "kids_apart", "end_age", "current_age"]
    private static let percents: Set = [
        "asset_down", "asset_rate", "asset_growth", "benefit_cut", "spending", "market_drop", "raise", "creep", "own_401k", "match_401k", "tax_drag", "withdraw_tax", "growth",
    ]

    private var isTick: Bool { decision.isEmpty && ["right_", "wrong_", "plan_b_"].contains { item.hasPrefix($0) } }
    private var isSwitch: Bool { isTick || ["on", "pay_steps", "married"].contains(item) }

    func title(in life: Life) -> String {
        if isTick { return life.label(item: item) }
        if item == "on" { return decision }
        let name = PlanChange.titles[item] ?? LifeItem.title(item)
        return decision.isEmpty ? name : "\(decision): \(name.prefix(1).lowercased() + name.dropFirst())"
    }

    func text(_ value: Int) -> String {
        if isSwitch { return value == 0 ? (isTick ? "not ticked" : "off") : (isTick ? "ticked" : "on") }
        let target = LifeItem.target(item)
        if PlanChange.ages.contains(item) { return String(value) }
        if PlanChange.percents.contains(target) { return LifeText.percent(value) }
        return LifeItem.isExpense(target) ? LifeText.perMonth(value) + " a month" : LifeText.perYear(value)
    }
}
