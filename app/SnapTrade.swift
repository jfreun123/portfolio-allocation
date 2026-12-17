import CryptoKit
import Foundation

struct SnapTradeCredentials {
    let clientId: String
    let consumerKey: String

    static func load() -> SnapTradeCredentials? {
        guard let clientId = Keychain.read("clientId"), let consumerKey = Keychain.read("consumerKey"),
            !clientId.isEmpty, !consumerKey.isEmpty
        else { return nil }
        return SnapTradeCredentials(clientId: clientId, consumerKey: consumerKey)
    }

    func save() -> Bool {
        Keychain.write("clientId", clientId) && Keychain.write("consumerKey", consumerKey)
    }

    static func clear() {
        Keychain.delete("clientId")
        Keychain.delete("consumerKey")
    }
}

struct SnapTradeAccount: Identifiable {
    let id: String
    let name: String
    let number: String
    let institution: String

    var title: String {
        let parts = [institution, name, number].filter { !$0.isEmpty }
        return parts.joined(separator: " · ")
    }
}

enum SnapTrade {
    typealias Fetch = (String) async throws -> Data

    static let host = "https://api.snaptrade.com"
    static let dashboard = URL(string: "https://dashboard.snaptrade.com/home")!
    private static let mappingKey = "snaptradeAccountMap"
    static let newAccount = "\u{1}new"

    static var mapping: [String: String] {
        get { UserDefaults.standard.dictionary(forKey: mappingKey) as? [String: String] ?? [:] }
        set { UserDefaults.standard.set(newValue, forKey: mappingKey) }
    }

    private static func escaped(_ text: String) -> String {
        text.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
    }

    static func signature(consumerKey: String, path: String, query: String) -> String {
        let canonical = "{\"content\":null,\"path\":\"\(escaped(path))\",\"query\":\"\(escaped(query))\"}"
        let key = SymmetricKey(data: Data(consumerKey.utf8))
        let code = HMAC<SHA256>.authenticationCode(for: Data(canonical.utf8), using: key)
        return Data(code).base64EncodedString()
    }

    static func liveFetch(_ credentials: SnapTradeCredentials) -> Fetch {
        { path in
            let timestamp = Int(Date().timeIntervalSince1970)
            let query = "clientId=\(credentials.clientId)&timestamp=\(timestamp)"
            guard let url = URL(string: "\(host)\(path)?\(query)") else {
                throw EngineError(message: "SnapTrade: cannot build a request for \(path).")
            }
            var request = URLRequest(url: url)
            request.setValue(
                signature(consumerKey: credentials.consumerKey, path: path, query: query),
                forHTTPHeaderField: "Signature")
            request.setValue("application/json", forHTTPHeaderField: "Accept")
            let (data, response) = try await URLSession.shared.data(for: request)
            let status = (response as? HTTPURLResponse)?.statusCode ?? 0
            guard (200..<300).contains(status) else {
                let detail = String(data: data.prefix(300), encoding: .utf8) ?? ""
                switch status {
                case 401, 403:
                    throw EngineError(message: "SnapTrade rejected the client ID or consumer key. \(detail)")
                case 402:
                    throw EngineError(
                        message: "A brokerage connection has expired. Reconnect it in the SnapTrade dashboard. \(detail)")
                case 429:
                    throw EngineError(message: "SnapTrade is rate limiting requests. Wait a minute and sync again.")
                default:
                    throw EngineError(message: "SnapTrade returned HTTP \(status) for \(path). \(detail)")
                }
            }
            return data
        }
    }

    static func fixtureFetch(_ directory: URL) -> Fetch {
        { path in
            let name = path.trimmingCharacters(in: CharacterSet(charactersIn: "/"))
                .replacingOccurrences(of: "/", with: "_")
            return try Data(contentsOf: directory.appendingPathComponent("\(name).json"))
        }
    }

    private static func list(_ data: Data) throws -> [[String: Any]] {
        let json = try JSONSerialization.jsonObject(with: data)
        if let array = json as? [[String: Any]] {
            return array
        }
        if let object = json as? [String: Any], let array = object["results"] as? [[String: Any]] {
            return array
        }
        throw EngineError(message: "SnapTrade sent a response in an unexpected shape.")
    }

    private static func text(_ object: [String: Any], _ keys: [String]) -> String {
        for key in keys {
            if let value = object[key] as? String, !value.isEmpty {
                return value
            }
        }
        return ""
    }

    private static func decimal(_ value: Any?) -> Decimal? {
        if let text = value as? String {
            return Decimal(string: text)
        }
        if let number = value as? NSNumber {
            return Decimal(string: number.stringValue)
        }
        return nil
    }

    private static func fixed(_ value: Decimal, places: Int) -> String {
        var input = value
        var rounded = Decimal()
        NSDecimalRound(&rounded, &input, places, .plain)
        return NSDecimalNumber(decimal: rounded).stringValue
    }

    private static func field(_ text: String) -> String {
        guard text.contains(where: { ",\"\n\r".contains($0) }) else { return text }
        return "\"" + text.replacingOccurrences(of: "\"", with: "\"\"") + "\""
    }

    static func accounts(_ fetch: Fetch) async throws -> [SnapTradeAccount] {
        var found: [SnapTradeAccount] = []
        for entry in try list(await fetch("/accounts/all")) {
            if let kind = entry["kind"] as? String, kind != "investment" {
                continue
            }
            let id = text(entry, ["id"])
            guard !id.isEmpty else { continue }
            found.append(
                SnapTradeAccount(
                    id: id,
                    name: text(entry, ["name", "display_name"]),
                    number: text(entry, ["number", "masked_account_number"]),
                    institution: text(entry, ["institution_name"])))
        }
        return found
    }

    private static func symbol(_ position: [String: Any]) -> (symbol: String, description: String) {
        if let instrument = position["instrument"] as? [String: Any] {
            return (text(instrument, ["symbol", "raw_symbol"]), text(instrument, ["description"]))
        }
        if let outer = position["symbol"] as? [String: Any] {
            if let inner = outer["symbol"] as? [String: Any] {
                return (text(inner, ["symbol", "raw_symbol"]), text(inner, ["description"]))
            }
            return (text(outer, ["symbol", "raw_symbol"]), text(outer, ["description"]))
        }
        return ("", "")
    }

    private static func cash(_ data: Data) throws -> Decimal {
        let json = try JSONSerialization.jsonObject(with: data)
        var total = Decimal()
        if let object = json as? [String: Any], let entries = object["cash"] as? [[String: Any]] {
            for entry in entries where (entry["currency"] as? String ?? "USD") == "USD" {
                total += decimal(entry["amount"]) ?? 0
            }
        } else if let entries = json as? [[String: Any]] {
            for entry in entries {
                total += decimal(entry["cash"]) ?? 0
            }
        }
        return total
    }

    static func label(for account: SnapTradeAccount, among accounts: [SnapTradeAccount], mapping: [String: String])
        -> String
    {
        if let mapped = mapping[account.id], mapped != newAccount, !mapped.isEmpty {
            return mapped
        }
        let base = account.name.isEmpty ? account.institution : account.name
        let isShared = accounts.filter { $0.name == account.name }.count > 1
        return isShared && !account.number.isEmpty ? "\(base) \(account.number)" : base
    }

    static func positionsCSV(_ fetch: Fetch, date: String, mapping: [String: String]) async throws -> String {
        let found = try await accounts(fetch)
        guard !found.isEmpty else {
            throw EngineError(
                message: "SnapTrade has no investment accounts yet. Connect a brokerage in the SnapTrade dashboard.")
        }
        var lines = ["date,account,broker,symbol,description,shares,price,value,cost_basis"]
        for account in found {
            let name = field(label(for: account, among: found, mapping: mapping))
            let broker = field(account.institution.isEmpty ? "SnapTrade" : account.institution)
            for position in try list(await fetch("/accounts/\(account.id)/positions/all")) {
                let (ticker, description) = symbol(position)
                guard !ticker.isEmpty, let units = decimal(position["units"]), units != 0,
                    let price = decimal(position["price"])
                else { continue }
                let cost = decimal(position["cost_basis"]).map { fixed($0 * units, places: 2) } ?? ""
                lines.append(
                    [
                        date, name, broker, field(ticker), field(description), fixed(units, places: 4),
                        fixed(price, places: 4), "", cost,
                    ].joined(separator: ","))
            }
            let balance = try cash(await fetch("/accounts/\(account.id)/balances/v2"))
            if balance != 0 {
                lines.append(
                    [date, name, broker, "CASH", "Cash", "", "", fixed(balance, places: 2), ""].joined(separator: ","))
            }
        }
        return lines.joined(separator: "\n") + "\n"
    }
}
