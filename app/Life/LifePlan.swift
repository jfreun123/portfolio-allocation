extension Decision {
    func effect(_ item: String) -> LifeValue? { effects.first { $0.item == item } }

    func value(_ item: String) -> Int? { effect(item)?.value }

    var partnerPay: Int? { value("partner_comp") ?? value("partner_pay") }

    var isMarriage: Bool { value("partner_comp") != nil }

    var savingsGoal: Int? { value("from_savings").flatMap { $0 > 0 ? $0 : nil } }

    var counts: Bool { isOn && !isWaiting }

    var canStartBySavings: Bool { isJob || ownsHome }

    var ownsHome: Bool { (value("asset_price") ?? 0) > 0 }

    var isOnce: Bool { !effects.isEmpty && effects.allSatisfy { ["one_off", "market_drop"].contains($0.item) } }
}

extension Life {
    struct Ending: Equatable {
        let text: String
        let help: String
    }

    var firstAge: Int { currentAge ?? 0 }
    var lastAge: Int { steps.first?.years.last?.age ?? 65 }
    var inflation: Int { value("raise") ?? 0 }
    var isChanged: Bool { steps.count > 1 }
    var path: [Decision] { decisions.filter(\.isOn) }
    var inOrder: [Decision] {
        decisions.enumerated()
            .sorted { orderKey($0.element, $0.offset) < orderKey($1.element, $1.offset) }
            .map(\.element)
    }
    var retiring: Decision? {
        path.filter { $0.isJob && $0.value("set:pay") == 0 && start($0) <= lastAge }.max { start($0) < start($1) }
    }
    var worstBet: Setback? { setbacks.max { ($0.alone.earliest ?? .max) < ($1.alone.earliest ?? .max) } }

    func savings(at age: Int) -> Int { steps.last?.years.first { $0.age == age }?.netWorthToday ?? 0 }

    var expenses: [LifeValue] {
        let all = base.filter { LifeItem.isExpense($0.item) }
        return all.filter { $0.item != LifeItem.everythingElse } + all.filter { $0.item == LifeItem.everythingElse }
    }

    func start(_ decision: Decision) -> Int { max(decision.fromAge ?? 0, firstAge) }

    private func orderKey(_ decision: Decision, _ added: Int) -> (Int, Int, Int) {
        (start(decision), decision.isMarriage ? 0 : 1, added)
    }

    func start(_ step: LifeStep) -> Int {
        decisions.first { $0.name == step.decision }.map(start) ?? firstAge
    }

    func end(_ decision: Decision) -> Int? {
        guard !decision.untilDecision.isEmpty else { return decision.untilAge }
        return path.first { $0.name == decision.untilDecision }.map(start)
    }

    func kidCostAges(_ item: String, _ decision: Decision) -> ClosedRange<Int> {
        let born = start(decision)
        let years = ["kids_daycare": 0...3, "kids_college": 18...21][item] ?? 4...17
        let youngest = born + decision.kidsApart * (decision.kidsCount - 1)
        return born + years.lowerBound...youngest + years.upperBound
    }

    var firstKid: String { path.first { $0.kind == DecisionKind.kids }?.kidsCount == 1 ? "Your kid" : "Your first kid" }

    func isMarried(at age: Int) -> Bool {
        path.contains { $0.isMarriage && start($0) <= age && end($0).map { age < $0 } ?? true }
    }

    func nextPartnerJob(_ decision: Decision) -> Int? {
        path.filter { $0.name != decision.name && $0.value("partner_pay") != nil && start($0) > start(decision) }.map(start).min()
    }

    func nextRent(_ decision: Decision) -> Decision? {
        guard decision.isOn, !decision.effects.isEmpty, decision.effects.allSatisfy({ $0.item == LifeItem.rent }) else { return nil }
        return path
            .filter { $0.name != decision.name && start($0) > start(decision) && $0.effect(LifeItem.rent) != nil }
            .min { start($0) < start($1) }
    }

    func ending(_ decision: Decision?) -> Ending {
        guard let decision else {
            let job = path.filter(\.isJob).map(start).min()
            return job.map { Ending(text: String($0), help: "Your job now ends at \($0), when the next one starts. Your other costs carry on until a decision changes them") }
                ?? Ending(text: "for good", help: "Nothing on your path ends this")
        }
        if decision.isOnce { return Ending(text: "once", help: "Happens once, at \(start(decision))") }
        let never = Ending(text: "for good", help: "Never ends")
        if decision.value("partner_pay") != nil {
            let ends = [nextPartnerJob(decision), decision.value("partner_until")].compactMap { $0 }
            return ends.min().map { Ending(text: String($0), help: "Their next change, or when they stop working") } ?? never
        }
        let last = end(decision)
        if let next = nextRent(decision), start(next) < last ?? .max {
            return Ending(text: String(start(next)), help: "“\(next.name)” sets your rent from \(start(next)). If that ends, this rent comes back")
        }
        return last.map { Ending(text: String($0), help: "Ends when you turn \($0), so its last full year is \($0 - 1)") } ?? never
    }

    var events: [Int: String] {
        let onPath = inOrder.compactMap { decision in steps.dropFirst().first { $0.decision == decision.name } }
        let starts = onPath.map { (start($0), $0.decision) }
        let ends = onPath.compactMap { step -> (Int, String)? in
            guard let decision = decisions.first(where: { $0.name == step.decision }), let age = end(decision) else { return nil }
            let isExplained = decision.milestones.contains { $0.age == age }
            let isEvent = ["You lose your job", "AI takes your job"].contains(step.decision)
            return age > start(step) && !isExplained && !isEvent ? (age, "\(decision.name) ends") : nil
        }
        let milestones = path.flatMap(\.milestones).map { ($0.age, $0.text) }
        let stops = path.compactMap { job -> (Int, String)? in
            guard (job.partnerPay ?? 0) > 0, let until = job.value("partner_until"), until > start(job) else { return nil }
            return until < nextPartnerJob(job) ?? .max ? (until, "Partner stops working") : nil
        }
        let sales = path.compactMap { home -> (Int, String)? in
            guard home.ownsHome, let age = home.value("asset_sold"), age > start(home) else { return nil }
            return (age, "Sell the home")
        }
        let pensions = path.compactMap { job in job.pensionFrom.map { ($0, "Pension starts") } }
        return Dictionary(starts + ends + milestones + stops + sales + pensions, uniquingKeysWith: { "\($0), \($1)" })
    }

    var growthOnceRetired: Int? {
        guard let retiring, retiring.counts, let growth = retiring.value("set:growth"), growth != value("growth") else { return nil }
        return growth
    }

    var yearNotes: [Int: String] {
        var notes = events
        func add(_ note: String, at age: Int) { notes[age] = [notes[age], note].compactMap { $0 }.joined(separator: ", ") }
        if let retiring, retiring.counts, (value("creep") ?? 0) != 0, (retiring.value("set:pay") ?? 0) == 0, (retiring.value("comp") ?? 0) == 0 {
            add("spending stops creeping up", at: start(retiring))
        }
        if let retiring, let growth = growthOnceRetired {
            add("growth \(growth < value("growth") ?? 0 ? "drops" : "rises") to \(LifeText.percent(growth))", at: start(retiring))
        }
        if path.contains(where: { ($0.value("health_until_65") ?? 0) > 0 && start($0) < 65 }) {
            add(notes[65] == nil ? "Medicare replaces your health insurance" : "Medicare starts", at: 65)
        }
        return notes
    }

    func stage(at age: Int) -> Stage? { stages.first { $0.firstAge <= age && age <= $0.lastAge } }

    func isAdded(_ template: String) -> Bool { decisions.contains { $0.kind == template } }

    func canAdd(_ template: String) -> Bool {
        if DecisionKind.once.contains(template) && isAdded(template) { return false }
        return template != DecisionKind.partnerJob || decisions.contains(where: \.isMarriage)
    }

    func difference(_ step: LifeStep) -> Int? {
        guard let other = without.first(where: { $0.decision == step.decision }) else { return nil }
        return (steps.last?.ending ?? 0) - other.ending
    }

    func breaksPlan(_ step: LifeStep) -> Bool {
        steps.last?.runsOut != nil && without.contains { $0.decision == step.decision && $0.runsOut == nil }
    }
}

extension LifeStep {
    var ending: Int { years.last?.netWorthToday ?? 0 }
}
