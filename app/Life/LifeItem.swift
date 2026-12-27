enum LifeItem {
    static let rent = "set:expense:Rent / owning"
    static let everythingElse = "expense:Everything else"
    static let education = "expense:Education / daycare"
    static let kids = ["kids_daycare", "kids_school", "kids_tuition", "kids_college"]

    private static let titles = [
        "pay": "Take-home pay", "retirement": "401(k) plans", "growth": "Investment growth",
        "mortgage": "Mortgage", "health_until_65": "Health insurance until 65", "partner_costs": "Partner's spending",
        "kids_daycare": "Daycare", "kids_tuition": "School", "kids_school": "After-school care and camps", "kids_college": "College",
    ]

    static func isExpense(_ item: String) -> Bool { item.hasPrefix("expense:") }

    static func target(_ item: String) -> String {
        item.hasPrefix("set:") || item.hasPrefix("add:") ? String(item.dropFirst(4)) : item
    }

    static func title(_ item: String) -> String {
        let name = target(item)
        return titles[name] ?? (isExpense(name) ? String(name.dropFirst(8)) : name)
    }

    static func unit(_ item: String) -> LifeUnit { target(item) == "growth" ? .percent : .dollars }

    static func isTypedYearly(_ item: String) -> Bool { ["pay", "retirement", "kids_tuition", "kids_college"].contains(target(item)) }

    static func isPaidOverYear(_ item: String) -> Bool { isTypedYearly(item) || isExpense(target(item)) }
}

enum DecisionKind {
    static let retire = "Retire / FI"
    static let marry = "Get married"
    static let teacher = "Become a teacher"
    static let everythingElse = "expense:Everything else"
    static let kids = "Have kids"
    static let rent = "Pay more rent"
    static let benefits = "Social Security"
    static let partnerJob = "Partner changes jobs"
    static let once: Set = [retire, marry, kids, benefits]
}
