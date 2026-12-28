import Foundation
import PortfolioEngine

struct EngineError: LocalizedError {
    let message: String
    var errorDescription: String? { message }
}

struct Slice: Decodable, Identifiable {
    let label: String
    let value: Int
    var id: String { label }
}

struct Holding: Decodable, Identifiable {
    let symbol: String
    let name: String
    let category: String
    let shares: String
    let price: String
    let value: Int
    let costBasis: Int?
    let note: String
    var id: String { symbol }
    var gain: Int? { costBasis.map { value - $0 } }
}

struct Account: Decodable, Identifiable {
    let name: String
    let broker: String
    let taxType: String
    let value: Int
    let holdings: [Holding]
    var id: String { name }
}

struct AllocationShift: Decodable, Identifiable {
    let label: String
    let oldValue: Int
    let newValue: Int
    var id: String { label }
}

struct Diff: Decodable {
    let from: String
    let to: String
    let oldTotal: Int
    let newTotal: Int
    let bought: Int
    let sold: Int
    let dividends: Int
    let price: Int
    let cash: Int
    let other: Int
    let allocation: [AllocationShift]
}

struct ReviewPart: Decodable, Identifiable {
    let account: String
    let oldShares: String
    let newShares: String
    let sharesChange: String
    let oldValue: Int
    let newValue: Int
    let impact: Int
    var id: String { account }
}

struct ReviewItem: Decodable, Identifiable {
    let account: String
    let symbol: String
    let event: String
    let suggested: String
    let reviewed: Bool
    let note: String
    let name: String
    let category: String
    let summary: String
    let priceDetail: String
    let oldShares: String
    let newShares: String
    let sharesChange: String
    let oldPrice: String
    let newPrice: String
    let priceChange: String
    let fromPrice: Int
    let fromShares: Int
    let oldValue: Int
    let newValue: Int
    let impact: Int
    let parts: [ReviewPart]
    var id: String { symbol }
}

struct UnmatchedReview: Decodable, Identifiable {
    let account: String
    let symbol: String
    let event: String
    var id: String { "\(account)|\(symbol)|\(event)" }
}

struct AuditCheck: Decodable, Identifiable {
    let name: String
    let verdict: String
    let detail: String
    var id: String { name }
}

struct Audit: Decodable {
    let passed: Bool
    let failed: Int
    let warned: Int
    let checks: [AuditCheck]
}

struct Mismatch: Decodable, Identifiable {
    let account: String
    let symbol: String
    let what: String
    let inSnapshot: String
    let inFile: String
    var id: String { "\(account)|\(symbol)|\(what)" }
}

struct Verification: Decodable {
    let source: String
    let fileDate: String
    let snapshotDate: String
    let positionsChecked: Int
    let mismatches: [Mismatch]
}

struct HistorySeries: Decodable, Identifiable {
    let label: String
    let values: [Int]
    var id: String { label }
}

struct HistoryDimension: Decodable, Identifiable {
    let name: String
    let series: [HistorySeries]
    var id: String { name }
}

struct WeeklyMismatch: Decodable, Identifiable {
    let date: String
    let account: String
    let symbol: String
    let held: String
    let rebuilt: String
    var id: String { "\(date)|\(account)|\(symbol)" }
}

struct WeeklyResult: Decodable {
    let weeks: Int
    let first: String
    let last: String
    let transactions: Int
    let notes: [String]
    let mismatches: [WeeklyMismatch]
}

struct AccountFlow: Decodable, Identifiable {
    let label: String
    let contributed: [Int]
    let income: [Int]
    var id: String { label }
}

struct BenchmarkLine: Decodable, Identifiable {
    let symbol: String
    let name: String
    let fundReturn: Int
    let dollarReturn: Int
    let values: [Int]
    var id: String { symbol }
}

struct RiskRow: Decodable, Identifiable {
    let symbol: String
    let name: String
    let volatility: Int
    let sharpe: Int
    let hasSortino: Bool
    let sortino: Int
    let worstDrop: Int
    let beta: Int
    var id: String { symbol }
}

struct Risk: Decodable {
    let weeks: Int
    let fewestWeeks: Int
    let riskFree: Int
    let rows: [RiskRow]
}

struct SwingShare: Decodable, Identifiable {
    let category: String
    let label: String
    let money: Int
    let swing: Int
    var id: String { "\(category)|\(label)" }
}

struct Swings: Decodable {
    let weeks: Int
    let labels: [SwingShare]
    let holdings: [SwingShare]
}

struct YearFigure: Decodable {
    let typed: Int?
    let filled: Int?
}

struct YearRow: Decodable, Identifiable {
    let year: Int
    let filledThrough: String
    let income: YearFigure
    let expenses: YearFigure
    let contribution: YearFigure
    let performance: YearFigure
    let outside: YearFigure
    let netWorth: YearFigure
    let change: Int?
    let changeRate: Int?
    let notes: String
    var id: Int { year }

    static func blank(_ year: Int) -> YearRow {
        let empty = YearFigure(typed: nil, filled: nil)
        return YearRow(
            year: year, filledThrough: "", income: empty, expenses: empty, contribution: empty, performance: empty,
            outside: empty, netWorth: empty, change: nil, changeRate: nil, notes: "")
    }
}

struct YearReview: Decodable {
    let account: String
    let broker: String
    let accounts: [String]
    let rows: [YearRow]
}

struct LifeValue: Decodable, Identifiable {
    let item: String
    let value: Int
    let fallback: Int
    let isTyped: Bool
    let before: Int?
    var id: String { item }
}

struct Pay: Decodable {
    let isGiven: Bool
    let total: Int
    let federal: Int
    let state: Int
    let city: Int
    let payroll: Int
    let own: Int
    let match: Int
    let takeHome: Int
}

struct Partner: Decodable {
    let takeHome: Int
    let saved: Int
}

struct Milestone: Decodable {
    let age: Int
    let text: String
}

struct Decision: Decodable, Identifiable {
    let name: String
    let about: String
    let kind: String
    let untilDecision: String
    let warning: String
    let isJob: Bool
    let partner: Partner?
    let isOn: Bool
    let isWaiting: Bool
    let fromAge: Int?
    let fromAgeFallback: Int?
    let isFromAgeTyped: Bool
    let untilAge: Int?
    let forYears: Int?
    let earliest: Int?
    let earliestLeavingNothing: Int?
    let pensionFrom: Int?
    let milestones: [Milestone]
    let effects: [LifeValue]
    let pay: Pay?
    var id: String { name }
}

struct LifeYear: Decodable, Identifiable, Equatable {
    let age: Int
    let invested: Int
    let netWorth: Int
    let assets: Int
    let investedToday: Int
    let netWorthToday: Int
    let assetsToday: Int
    let contributed: Int
    let contributedToday: Int
    let payToday: Int
    let housingToday: Int
    let costsToday: Int
    let priceLevel: Int
    let partnerToday: Int
    let owedToday: Int
    var id: Int { age }

    init(from decoder: Decoder) throws {
        var values = try decoder.unkeyedContainer()
        age = try values.decode(Int.self)
        invested = try values.decode(Int.self)
        netWorth = try values.decode(Int.self)
        assets = try values.decode(Int.self)
        investedToday = try values.decode(Int.self)
        netWorthToday = try values.decode(Int.self)
        assetsToday = try values.decode(Int.self)
        contributed = try values.decode(Int.self)
        contributedToday = try values.decode(Int.self)
        payToday = try values.decode(Int.self)
        housingToday = try values.decode(Int.self)
        costsToday = try values.decode(Int.self)
        priceLevel = try values.decode(Int.self)
        partnerToday = try values.decode(Int.self)
        owedToday = try values.decode(Int.self)
    }
}

struct BudgetLine: Decodable, Identifiable {
    let item: String
    let amount: Int
    let source: String
    var id: String { "\(item)|\(source)" }
}

struct Stage: Decodable {
    let firstAge: Int
    let lastAge: Int
    let ownPay: Int
    let partnerPay: Int
    let contributed: Int
    let budget: [BudgetLine]
    let income: [BudgetLine]

    var spent: Int { budget.reduce(0) { $0 + $1.amount } }
    var housing: Int { budget.filter { ["mortgage", "expense:Rent / owning"].contains($0.item) }.reduce(0) { $0 + $1.amount } }
    var received: Int { ownPay + partnerPay }
    var left: Int { received - spent }
    var saved: Int { left + contributed }
}

struct Shortfall: Decodable {
    let firstAge: Int
    let lastAge: Int
    let worst: Int
}

struct BetOutcome: Decodable, Equatable {
    let runsOut: Int?
    let earliest: Int?
}

struct PayFrom: Decodable {
    let age: Int
    let total: Int
}

struct Story: Decodable {
    let pay: [PayFrom]
    let married: Int?
    let partnerPay: Int
    let partnerUntil: Int?
    let firstKid: Int?
    let growth: Int
    let raise: Int
}

struct Action: Decodable {
    let item: String
    let until: String
    let months: Int?
    let saved: Int
    let couldStop: Bool
    let canStop: Bool
}

struct ReplayStart: Decodable, Identifiable {
    let year: Int
    let runsOut: Int?
    var id: Int { year }
}

struct ReplayYear: Decodable, Identifiable {
    let age: Int
    let year: Int
    let stocks: Int?
    let bonds: Int?
    let inflation: Int?
    let growth: Int
    let opened: Int
    let made: Int
    let moved: Int
    let closed: Int
    let planned: Int
    let isBroke: Bool
    var id: Int { age }
}

struct ReplayYears: Decodable {
    let years: [ReplayYear]
}

struct Replay: Decodable {
    let age: Int
    let safeAge: Int?
    let starts: [ReplayStart]
}

struct PlanChange: Decodable, Identifiable {
    let decision: String
    let item: String
    let now: Int
    let there: Int
    var id: String { "\(decision)|\(item)" }
}

struct PlanSummary: Decodable, Identifiable {
    let name: String
    let problem: String
    let outcome: BetOutcome
    let safeAge: Int?
    let stops: Int?
    let atSixty: Int?
    let spentAfter: Int?
    let atEnd: Int
    let homeAtEnd: Int
    let lastAge: Int
    let ticked: Int
    let changes: [PlanChange]
    var id: String { name }
}

struct Plans: Decodable {
    let plans: [PlanSummary]
}

struct Track: Decodable, Identifiable {
    let period: String
    let from: String
    let to: String
    let opened: Int
    let saved: Int
    let earned: Int
    let plannedSaved: Int
    let plannedEarned: Int
    let yearly: Int
    let yearlyPlanned: Int
    let months: Int?
    let monthsAtPace: Int?
    var id: String { period }
}

struct Goal: Decodable {
    let from: String
    let to: String
    let opened: Int
    let saved: Int
    let earned: Int
    let intoRetirement: Int
    let once: Int
    var total: Int { opened + saved + earned + once }
}

struct Tracks: Decodable {
    let tracks: [Track]
    var goal: Goal?
}

protocol Tickable {
    var item: String { get }
    var isMoot: Bool { get }
    var blockedBy: String { get }
    var opposite: String { get }
}

struct Fix: Decodable, Tickable {
    let item: String
    let without: BetOutcome
    let with: BetOutcome
    let isMoot: Bool
    let blockedBy: String
    let opposite: String
}

struct Setback: Decodable, Identifiable, Tickable {
    let bet: String
    let decision: String
    let next: String
    let age: Int
    let isTicked: Bool
    let isGood: Bool
    let amount: Int
    let alone: BetOutcome
    let isMoot: Bool
    let blockedBy: String
    let opposite: String
    var id: String { bet }
    var item: String { (isGood ? "right_" : "wrong_") + bet }
}

struct LifeStep: Decodable {
    let decision: String
    let runsOut: Int?
    let years: [LifeYear]
}

struct Life: Decodable {
    let today: Int
    let stocksPercent: Int
    let mixGrowth: Int
    let pay: Pay
    let lastsTo: Int
    let leftBehind: Int?
    let leftInHome: Int?
    let birthDate: String
    let currentAge: Int?
    let ageFromBirth: Int?
    let templates: [String]
    let base: [LifeValue]
    let decisions: [Decision]
    let steps: [LifeStep]
    let without: [LifeStep]
    let stages: [Stage]
    let setbacks: [Setback]
    let fixes: [Fix]
    let actions: [Action]
    let replay: Replay?
    let together: BetOutcome
    let withPlanB: BetOutcome
    let room: Int?
    let story: Story
    let asTicked: [Life]
    let shortfall: Shortfall?
    let mistake: Int?

    func entry(_ item: String) -> LifeValue? {
        base.first { $0.item == item }
    }

    func value(_ item: String) -> Int? {
        entry(item)?.value
    }
}

struct GainPeriod: Decodable {
    let name: String
    let from: String
}

struct GainRow: Decodable, Identifiable {
    let label: String
    let value: Int
    let gain: [Int]
    let hasRate: [Bool]
    let rate: [Int]
    var id: String { label }
}

struct HoldingGain: Decodable {
    let account: String
    let category: String
    let row: GainRow
}

struct MergedHistory: Decodable {
    let kept: Int
    let fetched: Int
    let first: String
    let symbols: [String]
}

struct Gains: Decodable {
    let to: String
    let periods: [GainPeriod]
    let accounts: [GainRow]
    let labels: [GainRow]
    let holdings: [HoldingGain]
    let total: GainRow
}

struct Contributions: Decodable {
    let months: [String]
    let accounts: [HistorySeries]
    let income: [Int]
}

struct History: Decodable {
    let dates: [String]
    let estimated: [Bool]
    let total: [Int]
    let contributed: [Int]
    let earned: [Int]
    let cumulativeReturn: [Int]
    let income: [Int]
    let price: [Int]
    let averageInvested: Int
    let dollarReturn: Int
    let exactFlows: Bool
    let benchmarks: [BenchmarkLine]
    let risk: Risk
    let accountFlows: [AccountFlow]
    let dimensions: [HistoryDimension]
}

struct Reconcile: Decodable {
    let reconciled: Bool
    let openItems: Int
    let totalItems: Int
    let reviewable: Bool
    let items: [ReviewItem]
    let unmatched: [UnmatchedReview]
}

struct Overview: Decodable {
    let dates: [String]
    let date: String
    let version: Int
    let total: Int
    let accounts: [Account]
    let byCategory: [Slice]
    let byGroup: [Slice]
    let byAssetClass: [Slice]
    let byAccount: [Slice]
    let byTaxType: [Slice]
    let defaultFrom: String
    let diff: Diff?
    let reconcile: Reconcile?
    let audit: Audit
}

struct ImportResult: Decodable {
    let source: String
    let date: String
    let accountCount: Int
    let total: Int
    let merged: Bool
    let baseDate: String
    let carriedForward: [String]
    let warnings: [String]
    let addedAccounts: [String]
    let addedSecurities: [String]
    let renamed: [String]
}

enum Engine {
    private struct Envelope: Decodable {
        let ok: Bool
        let error: String?
    }

    private struct Empty: Decodable {}

    private static func decode<T: Decodable>(_ raw: UnsafeMutablePointer<CChar>?) throws -> T {
        guard let raw else {
            throw EngineError(message: "The engine returned nothing.")
        }
        defer { pf_free(raw) }
        let data = Data(String(cString: raw).utf8)
        let decoder = JSONDecoder()
        decoder.keyDecodingStrategy = .convertFromSnakeCase
        guard data.starts(with: Data(#"{"ok":true"#.utf8)) else {
            let envelope = try decoder.decode(Envelope.self, from: data)
            throw EngineError(message: envelope.error ?? "The engine reported an unknown error.")
        }
        return try decoder.decode(T.self, from: data)
    }

    static let logFile = FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Logs/Portfolio/portfolio.log")

    static func startLog() throws {
        let _: Empty = try decode(pf_log_to(logFile.path))
    }

    static func log(_ text: String) { pf_log(text) }

    static func overview(dataDirectory: String, date: String, from: String = "") throws -> Overview {
        try decode(pf_overview(dataDirectory, date, from))
    }

    static func history(dataDirectory: String, includeEstimates: Bool = false, from: String = "") throws -> History {
        try decode(pf_history(dataDirectory, includeEstimates ? 1 : 0, from))
    }

    static func mergeTransactions(dataDirectory: String, fetched: String) throws -> MergedHistory {
        try decode(pf_merge_transactions(dataDirectory, fetched))
    }

    static func gains(dataDirectory: String) throws -> Gains {
        try decode(pf_gains(dataDirectory))
    }

    static func swings(dataDirectory: String, from: String) throws -> Swings {
        try decode(pf_swings(dataDirectory, from))
    }

    static func contributions(dataDirectory: String) throws -> Contributions {
        try decode(pf_contributions(dataDirectory))
    }

    static func buildEstimates(dataDirectory: String, start: String) throws -> WeeklyResult {
        try decode(pf_build_estimates(dataDirectory, start))
    }

    private struct BackupResult: Decodable {
        let path: String
    }

    static func setCategory(dataDirectory: String, symbol: String, category: String) throws {
        let _: Empty = try decode(pf_set_category(dataDirectory, symbol, category))
    }

    static func setTaxType(dataDirectory: String, account: String, taxType: String) throws {
        let _: Empty = try decode(pf_set_tax_type(dataDirectory, account, taxType))
    }

    static func years(dataDirectory: String, account: String) throws -> YearReview {
        try decode(pf_years(dataDirectory, account))
    }

    static func setYear(dataDirectory: String, year: Int, field: String, value: String) throws {
        let _: Empty = try decode(pf_set_year(dataDirectory, String(year), field, value))
    }

    static func life(dataDirectory: String) throws -> Life {
        try decode(pf_life(dataDirectory))
    }

    static func plans(dataDirectory: String) throws -> [PlanSummary] {
        let found: Plans = try decode(pf_plans(dataDirectory))
        return found.plans
    }

    static func replay(dataDirectory: String, from year: Int) throws -> [ReplayYear] {
        let found: ReplayYears = try decode(pf_replay(dataDirectory, Int32(year)))
        return found.years
    }

    static func tracks(dataDirectory: String) throws -> Tracks {
        try decode(pf_track(dataDirectory))
    }

    static func savePlan(dataDirectory: String, name: String) throws {
        let _: Empty = try decode(pf_save_plan(dataDirectory, name))
    }

    static func usePlan(dataDirectory: String, name: String) throws {
        let _: Empty = try decode(pf_use_plan(dataDirectory, name))
    }

    static func deletePlan(dataDirectory: String, name: String) throws {
        let _: Empty = try decode(pf_delete_plan(dataDirectory, name))
    }

    static func setBirthDate(dataDirectory: String, date: String) throws {
        let _: Empty = try decode(pf_set_birth_date(dataDirectory, date))
    }

    static func setLife(dataDirectory: String, kind: String, name: String, item: String, value: String) throws {
        let _: Empty = try decode(pf_set_life(dataDirectory, kind, name, item, value))
    }

    static func addDecision(dataDirectory: String, template: String, name: String) throws {
        let _: Empty = try decode(pf_add_decision(dataDirectory, template, name))
    }

    static func renameDecision(dataDirectory: String, from: String, to: String) throws {
        let _: Empty = try decode(pf_rename_decision(dataDirectory, from, to))
    }

    static func deleteDecision(dataDirectory: String, name: String) throws {
        let _: Empty = try decode(pf_delete_decision(dataDirectory, name))
    }

    static func backup(dataDirectory: String, destination: String) throws -> String {
        let result: BackupResult = try decode(pf_backup(dataDirectory, destination))
        return result.path
    }

    static func verify(dataDirectory: String, path: String) throws -> Verification {
        try decode(pf_verify(dataDirectory, path))
    }

    static func importFile(dataDirectory: String, path: String) throws -> ImportResult {
        try decode(pf_import(dataDirectory, path))
    }

    private struct Resolved: Decodable {
        let account: String
    }

    static func resolveAccount(dataDirectory: String, label: String) -> String? {
        let resolved: Resolved? = try? decode(pf_resolve_account(dataDirectory, label))
        guard let name = resolved?.account, !name.isEmpty else { return nil }
        return name
    }

    static func review(
        dataDirectory: String, date: String, account: String, symbol: String, event: String, note: String
    ) throws {
        let _: Empty = try decode(pf_review(dataDirectory, date, account, symbol, event, note))
    }
}
