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
    let events = try folder.life().events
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

@Test func marriageComesFirstAtTheSameAge() throws {
    let folder = try Folder()
    try folder.add("Pay more rent", at: 33)
    try folder.add("Become a teacher", at: 31)
    try folder.add("Get married", at: 31)
    let life = try folder.life()
    #expect(life.inOrder.map(\.name) == ["Get married", "Become a teacher", "Pay more rent"])
    #expect(life.events[31] == "Get married, Become a teacher")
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

@Test func kidCostsAreBudgetLines() throws {
    let folder = try Folder()
    try folder.set("base", "", "expense:Education / daycare", "0")
    try folder.add("Have kids", at: 32)
    let life = try folder.life()
    let budget = try #require(Budget.from(life.decisions[0], in: life))
    let kids = budget.costs.filter(\.isKidCost)
    #expect(kids.map(\.title) == ["Daycare", "After-school care and camps", "School", "College"])
    #expect(kids.map(\.isLater) == [false, true, true, true])
    #expect(kids.last?.note == "from 50 to 55")
    #expect(!budget.costs.contains { $0.id == LifeItem.education })
    #expect(budget.costs.reduce(0) { $0 + $1.now } == budget.stage.spent)
}

@Test func actualDollarsAddInflation() throws {
    let folder = try Folder()
    try folder.set("base", "", "raise", "3")
    try folder.set("base", "", "creep", "1")
    try folder.add("Pay more rent", at: 40)
    let life = try folder.life()
    let stage = try #require(life.stage(at: 40))
    let index = try #require(life.stages.firstIndex { $0.firstAge == 40 })
    let today = Budget.at(stage, after: life.stages[index - 1], in: life)
    let actual = Budget.at(stage, after: life.stages[index - 1], in: life, dollars: .actual)
    let food = { (budget: Budget) in budget.costs.first { $0.title == "Food" }?.now ?? 0 }
    #expect(abs(food(today) - Int(1_200_000 * pow(1.01, 10))) <= 1)
    #expect(abs(food(actual) - Int(1_200_000 * pow(1.01 * 1.03, 10))) <= 2)
    #expect(actual.costs.allSatisfy { $0.owner == nil })
    #expect(today.costs.first { $0.title == "Food" }?.math.contains("set at 30 by Starting expenses") == true)
}

@Test func decisionAmountsAreEditedInTheBudget() throws {
    let folder = try Folder()
    try folder.add("Become a teacher", at: 35)
    try folder.add("Get married", at: 33)
    let life = try folder.life()
    let teaching = try #require(life.decisions.first { $0.kind == "Become a teacher" })
    let job = try #require(Budget.from(teaching, in: life))
    #expect(job.income.first { $0.id == "comp" }?.isBeforeTax == true)
    #expect(job.income.first { $0.id == "pay" }?.entry?.item == "set:pay")
    #expect(job.income.filter { !$0.isBeforeTax }.reduce(0) { $0 + $1.now } == job.stage.received)
    let wedding = try #require(life.decisions.first { $0.isMarriage })
    #expect(Budget.from(wedding, in: life)?.income.first { $0.id == "partner_total" }?.entry?.item == "partner_comp")
}

@Test func aJobCanStartOnceEnoughIsSaved() throws {
    let folder = try Folder()
    try folder.add("Become a teacher", at: 50)
    try folder.set("decision", "Become a teacher", "from_savings", "500000")
    let life = try folder.life()
    let teaching = try #require(life.decisions.first)
    #expect(teaching.savingsGoal == 50_000_000)
    #expect(teaching.canStartBySavings)
    #expect(life.savings(at: life.start(teaching)) >= 50_000_000)
    #expect(life.savings(at: life.start(teaching) - 1) < 50_000_000)
    #expect(life.setbacks.contains { $0.bet == "growth" })
}

@Test func betsAreSpelledOut() throws {
    let folder = try Folder()
    try folder.set("base", "", "growth", "8")
    try folder.add("Change jobs", at: 32)
    try folder.set("decision", "Change jobs", "comp", "700000")
    try folder.add("Get married", at: 33)
    try folder.set("decision", "Get married", "partner_comp", "150000")
    let life = try folder.life()
    #expect(life.bets.dropFirst().map(\.text) == ["You land a $700K job at 32", "It lasts for good", "You get married at 33", "Your partner earns $150K a year", "You stay married", "You have no major health problem", "Nobody needs years of care", "Investments grow 8% a year", "Inflation is 3%", "Your spending only follows inflation"])
    #expect(life.bets.first?.text.hasSuffix("job until 32") == true)
    #expect(life.decisions.map { life.bet(on: $0.name) } == [.work, .family])
}

@Test func tickingABetUnticksWhatItRulesOut() throws {
    let folder = try Folder()
    try folder.add("Change jobs", at: 32)
    try folder.set("decision", "Change jobs", "comp", "700000")
    try folder.set("base", "", "wrong_job_late", "1")
    try folder.set("base", "", "wrong_growth", "1")
    let life = try folder.life()
    #expect(life.ticked.map(\.bet) == ["job_late", "growth"])
    let never = try #require(life.setbacks.first { $0.bet == "job_never" })
    #expect(life.ticking(never).map(\.item) == ["wrong_job_never"])
    let early = try #require(life.setbacks.first { $0.bet == "job_early" })
    #expect(life.ticking(early).map(\.item) == ["right_job_early", "wrong_job_late"])
    #expect(life.ticking(early).map(\.value) == ["1", ""])
    try folder.set("base", "", "wrong_job_never", "1")
    let gone = try folder.life()
    #expect(gone.counted.map(\.bet) == ["job_never", "growth"])
    let late = try #require(gone.setbacks.first { $0.bet == "job_late" })
    #expect(gone.whyMoot(late) == "not if the $700K job never comes")
    #expect(!life.isOn("plan_b_skip_home"))
    try folder.set("base", "", "plan_b_skip_home", "1")
    #expect(try folder.life().isOn("plan_b_skip_home"))
}

@Test func tickedBetsAreToldAsOneStory() throws {
    let folder = try Folder()
    try folder.set("base", "", "comp", "240000")
    try folder.add("Change jobs", at: 34)
    try folder.set("decision", "Change jobs", "comp", "700000")
    try folder.set("base", "", "bad_lost_age", "32")
    try folder.set("base", "", "wrong_job_lost", "1")
    #expect(try folder.life().workStory.told == "You earn $240K until 32, then $120K until 34, then $700K for good")
    try folder.set("base", "", "wrong_job_never", "1")
    let life = try folder.life()
    #expect(life.workStory.told == "You earn $240K until 32, then $120K for good")
    #expect(life.familyStory.told == "You don't marry")
    #expect(life.tickedLabels == ["The $700K job never comes", "You lose your job at 32"])
    let ticked = try #require(life.asTicked.first)
    #expect(ticked.events[32] == "You lose your job")
    #expect(ticked.events[34] == nil)
    #expect(life.events[34] == "Change jobs")
}

@Test func typedCostAlwaysShowsWhatItWas() throws {
    let folder = try Folder()
    try folder.add("Have kids", at: 32)
    try folder.set("decision", "Have kids", "set:expense:Food", "12000")
    let life = try folder.life()
    let budget = try #require(Budget.from(life.decisions[0], in: life))
    let food = try #require(budget.costs.first { $0.title == "Food" })
    #expect(food.before == 1_200_000)
    #expect(food.change == 0)
    #expect(food.isChanged)
}

@Test func typingWhatYouSpendAnywayIsNoChange() throws {
    let folder = try Folder()
    try folder.set("base", "", "creep", "5")
    try folder.add("Change jobs", at: 32)
    try folder.add("Have kids", at: 34)
    let life = try folder.life()
    let job = try #require(life.decisions.first { $0.name == "Change jobs" })
    let kids = try #require(life.decisions.first { $0.name == "Have kids" })
    let food = try #require(Budget.from(job, in: life)?.costs.first { $0.title == "Food" })
    let same = LifeText.perMonth(food.now)
    #expect(job.keepsCost(food, same))
    let before = LifeText.perMonth(try #require(food.before))
    #expect(before != same)
    #expect(job.keepsCost(food, before))
    #expect(!job.keepsCost(food, "1"))
    #expect(!job.keepsCost(food, ""))
    let rent = try #require(Budget.from(kids, in: life)?.costs.first { $0.id == "expense:Rent / owning" })
    #expect(!kids.keepsCost(rent, LifeText.perMonth(rent.now)))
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

@Test func ynabCategoriesFindTheirLine() {
    let category = { (group: String, name: String, monthly: Int) in YnabCategory(id: name, group: group, name: name, cents: monthly * 100) }
    let spending = YnabSpending(
        months: ["2026-01-01"], income: 0,
        categories: [
            category("Subscriptions", "Netflix", 7), category("Subscriptions", "Citi Bike", 24), category("Activities", "Poker", 48),
            category("Activities", "Therapy", 5), category("Bills", "Renters Insurance", 10), category("Other", "Haircuts", 40),
            category("Other", "Mystery", 10), category("Other", "Big Thing", 30), category("Savings", "Roth IRA", 600),
        ])
    let existing = ["Health", "Everything else"]
    let budget = Ynab.budget(spending, choices: [:], existing: existing)
    #expect(
        budget.map(\.line) == [
            "Health", "Transportation", "Subscriptions", "Activities", "Personal care", "Insurance", "Everything else", "Big Thing",
        ])
    #expect(budget.map(\.yearly) == [6_000, 28_800, 8_400, 57_600, 48_000, 12_000, 12_000, 36_000])
    let contents = Ynab.contents(spending, choices: [:], existing: existing)
    #expect(contents["Everything else"] == "Mystery $10")
    #expect(contents["Savings"] == nil)
}

@Test func aStageShowsOnlyItsBiggestChanges() throws {
    let folder = try Folder()
    for item in ["Clothes", "Gifts", "Insurance", "Shopping"] { try folder.set("base", "", "expense:\(item)", "1200") }
    try folder.add("Have kids", at: 34)
    let life = try folder.life()
    let index = try #require(life.stages.firstIndex { $0.firstAge == 34 })
    let budget = Budget.at(life.stages[index], after: life.stages[index - 1], in: life)
    let shown = budget.highlights(budget.biggest)
    #expect(shown.costs.count <= 6)
    #expect(shown.costs.allSatisfy { abs($0.change) >= 120_000 })
    #expect(shown.costs.count + shown.rest.count == budget.costs.count)
    #expect(shown.income.isEmpty)
    let kept = shown.costs.map(\.now).reduce(0, +) + shown.rest.map(\.now).reduce(0, +)
    #expect(kept == budget.costs.map(\.now).reduce(0, +))
}

@Test func equalPayIsToldOnce() throws {
    let folder = try Folder()
    try folder.set("base", "", "comp", "240000")
    try folder.set("base", "", "bad_ai_age", "33")
    try folder.set("base", "", "bad_ai_pay", "240000")
    try folder.set("base", "", "wrong_job_replaced", "1")
    #expect(try folder.life().workStory.told == "You earn $240K for good")
}

@Test func theVerdictCountsWhatTheGoalSurvives() throws {
    let folder = try Folder()
    try folder.set("base", "", "comp", "240000")
    try folder.add("Retire / FI", at: 60)
    let life = try folder.life()
    let verdict = life.verdict
    #expect(verdict.tried == life.setbacks.filter { !$0.isGood }.count)
    #expect(verdict.broken.allSatisfy { ($0.alone.earliest ?? 200) > 60 })
    #expect(verdict.survived.allSatisfy { ($0.alone.earliest ?? 200) <= 60 })
    #expect((verdict.level == .out) == ((life.planned.earliest ?? 200) > 60))
}

@Test func actionsAreToldInYearsAndMonths() {
    let told = { (months: Int?) in Action(item: "", until: "", months: months, saved: 0, couldStop: true, canStop: months != nil).effect }
    #expect(told(9) == "9 months sooner")
    #expect(told(-13) == "1 year 1 month later")
    #expect(told(24) == "2 years sooner")
    #expect(told(0) == "under a month")
    #expect(told(nil) == "never retire")
}

@Test func kidCostsLastUntilTheYoungestIsDone() throws {
    let folder = try Folder()
    try folder.set("base", "", "comp", "240000")
    try folder.add("Have kids", at: 32)
    let ages = { (item: String) throws -> ClosedRange<Int> in
        let life = try folder.life()
        return life.kidCostAges(item, try #require(life.decisions.first { $0.name == "Have kids" }))
    }
    #expect(try ages("kids_daycare") == 32...37)
    try folder.set("decision", "Have kids", "kids_count", "3")
    try folder.set("decision", "Have kids", "kids_apart", "3")
    #expect(try ages("kids_daycare") == 32...41)
    #expect(try ages("kids_college") == 50...59)
    try folder.set("decision", "Have kids", "kids_count", "1")
    #expect(try ages("kids_college") == 50...53)
    #expect(try folder.life().familyStory.told.contains("Kid at 32"))
}

@Test func theHeadlineSaysWhenLeavingMoneyIsWhatHoldsYouBack() throws {
    let folder = try Folder()
    try folder.set("base", "", "comp", "200000")
    try folder.add("Retire / FI", at: 60)
    #expect(try #require(folder.life().headline).hasPrefix("You can retire at"))
    try folder.set("decision", "Retire / FI", "leave", "20000000")
    let life = try folder.life()
    #expect(try #require(life.headline).contains("leave $20.0M behind"))
    #expect(life.outlook.contains("short of the $20.0M you want to leave"))
}

@Test func theSuggestedAgeWorksInThreeOutOfFourSetbacks() throws {
    let folder = try Folder()
    try folder.set("base", "", "comp", "240000")
    try folder.add("Retire / FI", at: 60)
    let life = try folder.life()
    let age = try #require(life.suggestedAge)
    let works = { (age: Int) in life.badBets.filter { ($0.alone.earliest ?? 200) <= age }.count * 4 >= life.badBets.count * 3 }
    #expect(works(age))
    #expect(age == life.planned.earliest || !works(age - 1))
    try folder.set("decision", "Retire / FI", "leave", "90000000")
    #expect(try folder.life().suggestedAge == nil)
}

@Test func savedPlansSayWhatIsDifferent() throws {
    let folder = try Folder()
    try folder.add("Buy a home", at: 35)
    try folder.add("Retire / FI", at: 60)
    try Engine.savePlan(dataDirectory: folder.path, name: "With a home")
    try folder.set("decision", "Buy a home", "on", "0")
    try folder.set("decision", "Retire / FI", "from_age", "62")
    try folder.set("base", "", "wrong_growth", "1")
    try folder.set("base", "", "expense:Food", "24000")
    let plans = try Engine.plans(dataDirectory: folder.path)
    let life = try folder.life()
    let changes = Dictionary(uniqueKeysWithValues: plans[1].changes.map { ($0.title(in: life), "\($0.text($0.now)) to \($0.text($0.there))") })
    #expect(plans[0].isNow)
    #expect(changes["Buy a home"] == "off to on")
    #expect(changes["Retire / FI: starts at"] == "62 to 60")
    #expect(changes["Food"] == "$2,000 a month to $1,000 a month")
    #expect(changes.values.contains("ticked to not ticked"))
    #expect(changes.count == 4)
}

@Test func aSoldHomeAndAPensionAreEvents() throws {
    let folder = try Folder()
    try folder.add("Buy a home", at: 32)
    try folder.set("decision", "Buy a home", "asset_sold", "50")
    try folder.add("Become a teacher", at: 35)
    try folder.add("Retire / FI", at: 60)
    let life = try folder.life()
    #expect(life.mistake == nil)
    #expect(life.events[50] == "Sell the home")
    #expect(life.events[63] == "Pension starts")
    #expect(life.replay?.starts.count == 98)
    #expect(try Engine.tracks(dataDirectory: folder.path).tracks.isEmpty)
}

@Test func familyPaysForNoMoreThanTheHome() throws {
    let folder = try Folder()
    try folder.set("base", "", "comp", "240000")
    try folder.add("Buy a home", at: 40)
    try folder.set("decision", "Buy a home", "asset_price", "1000000")
    try folder.set("decision", "Buy a home", "asset_growth", "0")
    try folder.set("base", "", "right_home_help", "1")
    try folder.set("base", "", "good_home_help", "100000")
    #expect(try folder.life().homePaidByFamily == nil)
    try folder.set("base", "", "good_home_help", "5000000")
    let life = try folder.life()
    let cost = try #require(life.homePaidByFamily)
    #expect(cost > 0 && cost <= 100_000_000)
    #expect(life.moneyStory.told.contains("Family pays for your"))
}

@Test func startingExpensesAreCheckedAgainstYnab() throws {
    let beside = BudgetCheck.besideYnab
    #expect(beside(120_000, 120_000) == "about YNAB")
    #expect(beside(1_300_000, 1_200_000) == "about YNAB")
    #expect(beside(48_000, 4_800) == "$36 more than YNAB")
    #expect(beside(600_000, 1_200_000) == "$500 less than YNAB")
    #expect(beside(60_000, 0) == "not in YNAB")
    #expect(beside(0, 0).isEmpty)
    let life = try Folder().life()
    #expect(Budget.today(life).check == .none)
    let budget = Budget.today(life, contents: ["Food": "Food $1,000"])
    #expect(budget.check == .ynab)
    #expect(budget.costs.first { $0.title == "Food" }?.base == life.entry("expense:Food")?.fallback)
    #expect(budget.costs.first { $0.title == "Rent / owning" }?.base == 0)
}

@Test func laterBudgetsAreComparedWithNow() throws {
    #expect(BudgetCheck.thanNow(150, 100) == "+50%")
    #expect(BudgetCheck.thanNow(60, 100) == "−40%")
    #expect(BudgetCheck.thanNow(100, 100) == "same")
    #expect(BudgetCheck.thanNow(100, 0) == "new")
    #expect(BudgetCheck.each(300, 100) == "+50% each, for two")
    let folder = try Folder()
    try folder.set("base", "", "raise", "3")
    try folder.set("base", "", "creep", "1")
    try folder.add("Get married", at: 40)
    let life = try folder.life()
    let index = try #require(life.stages.firstIndex { $0.firstAge == 40 })
    let shares = [Dollars.today, .actual].map { dollars in
        let budget = Budget.at(life.stages[index], after: life.stages[index - 1], in: life, dollars: dollars)
        return BudgetCheck.thanNow(budget.stage.spent, budget.base)
    }
    #expect(shares[0] == shares[1])
    #expect(shares[0] == BudgetCheck.thanNow(life.stages[index].spent, 3_600_000))
}

@Test func spendingRoomCountsWhatIsAlreadyTicked() throws {
    let folder = try Folder()
    try folder.set("base", "", "comp", "90000")
    try folder.add("Retire / FI", at: 60)
    let plain = try #require(try folder.life().spendingRoom)
    #expect(plain == (try folder.life().room))
    try folder.set("base", "", "plan_b_spending", "40")
    try folder.set("base", "", "plan_b_spend_less", "1")
    let life = try folder.life()
    #expect(try #require(life.room) > plain)
    #expect(abs(try #require(life.spendingRoom) - plain) <= 1)
}

@Test func onlyTickedPartsOfTheStoryStandOut() throws {
    let folder = try Folder()
    try folder.set("base", "", "comp", "240000")
    try folder.set("base", "", "right_growth_more", "1")
    let life = try folder.life()
    #expect(life.moneyStory.map(\.isChanged) == [true, false])
    #expect(life.workStory.map(\.isChanged) == [false])
}

@Test func yearNotesSayWhyCostsLevelOff() throws {
    let folder = try Folder()
    try folder.add("Retire / FI", at: 59)
    #expect(try folder.life().yearNotes[59]?.contains("creeping") == false)
    try folder.set("base", "", "creep", "1")
    let life = try folder.life()
    #expect(life.yearNotes[59]?.contains("spending stops creeping up") == true)
    #expect(life.yearNotes[65] == "Medicare replaces your health insurance")
    #expect(life.events[65] == nil)
}

@Test func worthAddsUpAndSplitsTheHome() throws {
    let folder = try Folder()
    try folder.add("Buy a home", at: 35)
    try folder.add("Retire / FI", at: 59)
    let life = try folder.life()
    let worth = try #require(life.worth(at: 59))
    let year = try #require(life.steps.last?.years.first { $0.age == 59 })
    #expect(worth.savings == year.netWorthToday)
    #expect(worth.home > worth.owed && worth.owed > 0)
    #expect(worth.total == year.netWorthToday + year.assetsToday)
    #expect(life.worth(at: life.lastAge)?.owed == 0)
    let near = worth.rounded
    #expect(near.total == near.savings + near.home - near.owed && abs(near.total - worth.total) <= 1_500_000)
    #expect(Worth.text(123_456_700) == "$1.23M")
    #expect(Worth.text(-1_200_000) == "-$12K")
    #expect(life.worth(at: life.lastAge + 1) == nil)
}

@Test func slowerGrowthOnceRetiredIsSaid() throws {
    let folder = try Folder()
    try folder.set("base", "", "growth", "8")
    try folder.set("base", "", "good_growth", "11")
    try folder.set("base", "", "right_growth_more", "1")
    try folder.add("Retire / FI", at: 62)
    try folder.set("decision", "Retire / FI", "set:growth", "4")
    let life = try folder.life()
    #expect(life.moneyStory.first?.text == "Investments grow 11% until you retire, then 4%")
    #expect(life.yearNotes[62]?.contains("growth drops to 4%") == true)
    try folder.set("base", "", "expense:Food", "60000")
    let short = try folder.life()
    let age = try #require(short.steps.last?.runsOut)
    #expect(short.runsOutStory("savings") == (age < 62 ? "Savings run out at \(age)" : "If you retire at 62, savings run out at \(age)"))
    try folder.set("decision", "Retire / FI", "set:growth", "11")
    #expect(try folder.life().moneyStory.first?.text == "Investments grow 11%")
}

@Test func retiringLaterMovesTheTickedPlanOnly() throws {
    let folder = try Folder()
    try folder.add("Retire / FI", at: 45)
    #expect(try folder.life().value("plan_b_retire_age") == 50)
    let earliest = try #require(try folder.life().withPlanB.earliest)
    #expect(earliest > 45)
    let row = { (life: Life) throws in life.retiringThen(try #require(life.fixes.first { $0.item == "plan_b_retire" })) }
    try folder.set("base", "", "plan_b_retire", "1")
    try folder.set("base", "", "plan_b_retire_age", String(earliest))
    let life = try folder.life()
    let shown = try #require(life.asTicked.first)
    #expect(life.retiring.map(life.start) == 45)
    #expect(shown.retiring.map(shown.start) == earliest)
    #expect(shown.steps.last?.runsOut == nil)
    #expect(try row(life).text == "money lasts")
    #expect(life.tickedLabels == ["You retire at \(earliest)"])
    try folder.set("base", "", "plan_b_retire_age", String(earliest - 1))
    #expect(try row(folder.life()).isGood == false)
}

@Test func rentSaysWhatItRisesWith() throws {
    let folder = try Folder()
    try folder.set("base", "", "creep", "0")
    #expect(try folder.life().rentRises == "rising with inflation")
    try folder.set("base", "", "bad_creep", "2")
    try folder.set("base", "", "wrong_creep", "1")
    #expect(try folder.life().rentRises == "rising with inflation and creep")
}

@Test func aJobSkippedByRetiringIsSaid() throws {
    let folder = try Folder()
    try folder.set("base", "", "comp", "240000")
    try folder.add("Change jobs", at: 40)
    try folder.set("decision", "Change jobs", "comp", "70000")
    try folder.add("Retire / FI", at: 60)
    #expect(try folder.life().workStory.count == 1)
    try folder.set("base", "", "plan_b_retire", "1")
    try folder.set("base", "", "plan_b_retire_age", "40")
    #expect(try folder.life().workStory.last?.text == "No “Change jobs”: you retire at 40, just as it starts")
    try folder.set("base", "", "plan_b_retire_age", "41")
    #expect(try folder.life().workStory.told == "You earn $240K until 40, then $70K until you retire")
}
