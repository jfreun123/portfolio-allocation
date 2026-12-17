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
}

struct ReviewItem: Decodable, Identifiable {
    let account: String
    let symbol: String
    let event: String
    let suggested: String
    let reviewed: Bool
    let note: String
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
    var id: String { "\(account)|\(symbol)" }
}

struct UnmatchedReview: Decodable, Identifiable {
    let account: String
    let symbol: String
    let event: String
    var id: String { "\(account)|\(symbol)|\(event)" }
}

struct Reconcile: Decodable {
    let reconciled: Bool
    let openItems: Int
    let outstanding: Int
    let totalItems: Int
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
    let addedAccounts: [String]
    let addedSecurities: [String]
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

    static func review(
        dataDirectory: String, date: String, account: String, symbol: String, event: String, note: String
    ) throws {
        let _: Empty = try decode(pf_review(dataDirectory, date, account, symbol, event, note))
    }
}
