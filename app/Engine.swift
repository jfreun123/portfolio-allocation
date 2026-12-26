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
    let unclassified: [Int]
    let periodReturn: [Int]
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
    let outstanding: Int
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
        let envelope = try decoder.decode(Envelope.self, from: data)
        guard envelope.ok else {
            throw EngineError(message: envelope.error ?? "The engine reported an unknown error.")
        }
        return try decoder.decode(T.self, from: data)
    }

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
