import Foundation
import Testing

@testable import PortfolioApp

final class Folder {
    let path = FileManager.default.temporaryDirectory.appendingPathComponent("portfolio-app-\(UUID().uuidString)").path

    init() throws {
        try FileManager.default.createDirectory(atPath: path + "/snapshots", withIntermediateDirectories: true)
        for (item, value) in [("current_age", "30"), ("pay", "100000"), ("expense:Rent / owning", "24000"), ("expense:Food", "12000"), ("creep", "0")] {
            try set("base", "", item, value)
        }
    }

    deinit { try? FileManager.default.removeItem(atPath: path) }

    func set(_ kind: String, _ name: String, _ item: String, _ value: String) throws {
        try Engine.setLife(dataDirectory: path, kind: kind, name: name, item: item, value: value)
    }

    func add(_ template: String, at age: Int) throws {
        try Engine.addDecision(dataDirectory: path, template: template, name: template)
        try set("decision", template, "from_age", String(age))
    }

    func life() throws -> Life { try Engine.life(dataDirectory: path) }
}

@Test func textIsShortAndClear() {
    #expect(LifeText.short(123_456_700) == "$1.2M")
    #expect(LifeText.short(-9_200_000) == "-$92K")
    #expect(LifeText.percent(690) == "6.9%")
    #expect(LifeText.yearly(fromMonthly: "$1,500") == "18000.00")
    #expect(LifeText.yearly(fromMonthly: "") == "")
    #expect(LifeText.yearly(fromMonthly: "abc") == "abc")
}

@Test func milestonesNameTheKid() throws {
    let folder = try Folder()
    try folder.add("Have kids", at: 32)
    let events = try folder.life().events(crash: nil)
    #expect(events[32] == "Have kids")
    #expect(events[50] == "First kid starts college")
    #expect(events[52] == "Second kid starts college")
    #expect(events[56] == "Second kid finishes college")
    #expect(!events.values.contains { $0.contains("goes up") })
}

@Test func moneyOutIsSharedOnceMarried() throws {
    let folder = try Folder()
    try folder.add("Pay more rent", at: 31)
    try folder.add("Get married", at: 33)
    let life = try folder.life()
    let shared = life.stages.indices.map { Budget.at(life.stages[$0], after: nil, in: life).isShared }
    #expect(shared.first == false)
    #expect(shared.last == true)
    let wedding = try #require(life.decisions.first { $0.isMarriage })
    #expect(Budget.from(wedding, in: life)?.isShared == true)
    #expect(!Budget.today(life).isShared)
}

@Test func budgetComparesWithTheYearBefore() throws {
    let folder = try Folder()
    try folder.add("Pay more rent", at: 31)
    let life = try folder.life()
    let budget = try #require(Budget.from(life.decisions[0], in: life))
    let rent = try #require(budget.costs.first { $0.title == "Rent / owning" })
    #expect(rent.before == 2_400_000)
    #expect(rent.now == 4_740_000)
    #expect(rent.isChanged)
    #expect(rent.owner == .decision("Pay more rent"))
    #expect(budget.income.map(\.title) == ["Your job"])
}

@Test func budgetNowHoldsEveryCost() throws {
    let budget = Budget.today(try Folder().life())
    #expect(budget.costs.map(\.title) == ["Rent / owning", "Food"])
    #expect(budget.stage.spent == 3_600_000)
    #expect(budget.stage.left == 6_400_000)
    #expect(budget.costs.allSatisfy { $0.owner == .base && $0.isRemovable })
}

@Test func someDecisionsHappenOnce() throws {
    let folder = try Folder()
    #expect(try folder.life().canAdd("Partner changes jobs") == false)
    try folder.add("Get married", at: 32)
    try folder.add("Pay more rent", at: 31)
    let life = try folder.life()
    #expect(!life.canAdd("Get married"))
    #expect(life.canAdd("Pay more rent"))
    #expect(life.isAdded("Pay more rent"))
    #expect(!life.isAdded("Have kids"))
    #expect(life.canAdd("Partner changes jobs"))
}

@Test func homePaymentMatchesTheUsualFormula() {
    #expect(abs(HomeSums.payment(100_000, yearlyRate: 0.06) - 599.55) < 0.01)
    #expect(HomeSums.payment(36_000, yearlyRate: 0) == 100)
}

@Test func ynabGroupsFindTheirLine() {
    let category = { (group: String, name: String, monthly: Int) in YnabCategory(id: name, group: group, name: name, cents: monthly * 100) }
    let spending = YnabSpending(
        months: ["2026-01-01"], income: 0,
        categories: [
            category("Subscriptions", "Netflix", 7), category("Activities", "Poker", 48), category("Activities", "Therapy", 5),
            category("Bills", "Renters Insurance", 10), category("Stuff", "Big Thing", 500), category("Savings", "Roth IRA", 600),
        ])
    let budget = Ynab.budget(spending, choices: [:], existing: ["Health", "Everything else"])
    #expect(budget.map(\.line) == ["Health", "Subscriptions", "Activities", "Everything else", "Big Thing"])
    #expect(budget.map(\.yearly) == [6_000, 8_400, 57_600, 12_000, 600_000])
}
