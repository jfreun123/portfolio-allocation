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

struct Change: Decodable, Identifiable {
    let account: String
    let symbol: String
    let kind: String
    let detail: String
    let oldValue: Int
    let newValue: Int
    let market: Int
    let activity: Int
    let unattributed: Int
    var id: String { "\(account)|\(symbol)|\(kind)" }
}

struct Diff: Decodable {
    let from: String
    let to: String
    let oldTotal: Int
    let newTotal: Int
    let market: Int
    let activity: Int
    let unattributed: Int
    let changes: [Change]
}

struct ReconcileItem: Decodable, Identifiable {
    let account: String
    let symbol: String
    let kind: String
    let needed: Int
    let explained: Int
    let remaining: Int
    var id: String { "\(account)|\(symbol)" }
}

struct UnmatchedExplanation: Decodable, Identifiable {
    let account: String
    let symbol: String
    let reason: String
    let amount: Int
    var id: String { "\(account)|\(symbol)|\(reason)|\(amount)" }
}

struct Reconcile: Decodable {
    let reconciled: Bool
    let openItems: Int
    let outstanding: Int
    let items: [ReconcileItem]
    let unmatched: [UnmatchedExplanation]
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
    let diff: Diff?
    let reconcile: Reconcile?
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

    static func overview(dataDirectory: String, date: String) throws -> Overview {
        try decode(pf_overview(dataDirectory, date))
    }

    static func importFile(dataDirectory: String, path: String) throws -> ImportResult {
        try decode(pf_import(dataDirectory, path))
    }

    static func addExplanation(
        dataDirectory: String, date: String, account: String, symbol: String, reason: String, amount: String,
        note: String
    ) throws {
        let _: Empty = try decode(pf_add_explanation(dataDirectory, date, account, symbol, reason, amount, note))
    }
}
