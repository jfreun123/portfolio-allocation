import CryptoKit
import Foundation

struct SnapTradeCredentials {
    let clientId: String
    let consumerKey: String
    var userId = ""
    var userSecret = ""

    var hasUser: Bool { !userId.isEmpty && !userSecret.isEmpty }

    private static var cached: SnapTradeCredentials?
    private static var hasLoaded = false
    private static let item = "credentials"
    private static let legacyItems = ["clientId", "consumerKey", "userId", "userSecret"]

    private static func decode(_ text: String) -> SnapTradeCredentials? {
        guard let object = try? JSONSerialization.jsonObject(with: Data(text.utf8)) as? [String: String],
            let clientId = object["clientId"], let consumerKey = object["consumerKey"],
            !clientId.isEmpty, !consumerKey.isEmpty
        else { return nil }
        return SnapTradeCredentials(
            clientId: clientId, consumerKey: consumerKey, userId: object["userId"] ?? "",
            userSecret: object["userSecret"] ?? "")
    }

    private static func migrateLegacy() -> SnapTradeCredentials? {
        guard let clientId = Keychain.read("clientId"), let consumerKey = Keychain.read("consumerKey"),
            !clientId.isEmpty, !consumerKey.isEmpty
        else { return nil }
        let migrated = SnapTradeCredentials(
            clientId: clientId, consumerKey: consumerKey, userId: Keychain.read("userId") ?? "",
            userSecret: Keychain.read("userSecret") ?? "")
        if migrated.save() {
            for name in legacyItems {
                Keychain.delete(name)
            }
        }
        return migrated
    }

    static func load() -> SnapTradeCredentials? {
        if hasLoaded {
            return cached
        }
        hasLoaded = true
        if let text = Keychain.read(item), let stored = decode(text) {
            cached = stored
        } else {
            cached = migrateLegacy()
        }
        return cached
    }

    func save() -> Bool {
        let object = ["clientId": clientId, "consumerKey": consumerKey, "userId": userId, "userSecret": userSecret]
        guard let data = try? JSONSerialization.data(withJSONObject: object, options: [.sortedKeys]),
            let text = String(data: data, encoding: .utf8), Keychain.write(SnapTradeCredentials.item, text)
        else { return false }
        SnapTradeCredentials.cached = self
        SnapTradeCredentials.hasLoaded = true
        return true
    }

    static func clear() {
        Keychain.delete(item)
        for name in legacyItems {
            Keychain.delete(name)
        }
        cached = nil
        hasLoaded = true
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
    static let ignored = "\u{1}ignore"

    static var mapping: [String: String] {
        get { UserDefaults.standard.dictionary(forKey: mappingKey) as? [String: String] ?? [:] }
        set { UserDefaults.standard.set(newValue, forKey: mappingKey) }
    }

    private static func escaped(_ text: String) -> String {
        text.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
    }

    static let appUserId = "portfolio-mac-app"

    static func signature(consumerKey: String, path: String, query: String, content: String = "null") -> String {
        let canonical = "{\"content\":\(content),\"path\":\"\(escaped(path))\",\"query\":\"\(escaped(query))\"}"
        let key = SymmetricKey(data: Data(consumerKey.utf8))
        let code = HMAC<SHA256>.authenticationCode(for: Data(canonical.utf8), using: key)
        return Data(code).base64EncodedString()
    }

    private static func encoded(_ value: String) -> String {
        var allowed = CharacterSet.alphanumerics
        allowed.insert(charactersIn: "-._~")
        return value.addingPercentEncoding(withAllowedCharacters: allowed) ?? value
    }

    private static func send(
        _ credentials: SnapTradeCredentials, path: String, body: String? = nil, asUser: Bool, extraQuery: String = ""
    ) async throws -> Data {
        let timestamp = Int(Date().timeIntervalSince1970)
        var query = "clientId=\(encoded(credentials.clientId))&timestamp=\(timestamp)"
        if asUser, credentials.hasUser {
            query += "&userId=\(encoded(credentials.userId))&userSecret=\(encoded(credentials.userSecret))"
        }
        if !extraQuery.isEmpty {
            query += "&" + extraQuery
        }
        guard let url = URL(string: "\(host)\(path)?\(query)") else {
            throw EngineError(message: "SnapTrade: cannot build a request for \(path).")
        }
        var request = URLRequest(url: url)
        request.setValue(
            signature(consumerKey: credentials.consumerKey, path: path, query: query, content: body ?? "null"),
            forHTTPHeaderField: "Signature")
        request.setValue("application/json", forHTTPHeaderField: "Accept")
        if let body {
            request.httpMethod = "POST"
            request.httpBody = Data(body.utf8)
            request.setValue("application/json", forHTTPHeaderField: "Content-Type")
        }
        let (data, response) = try await URLSession.shared.data(for: request)
        let status = (response as? HTTPURLResponse)?.statusCode ?? 0
        guard (200..<300).contains(status) else {
            let detail = String(data: data.prefix(300), encoding: .utf8) ?? ""
            switch status {
            case 401, 403:
                throw EngineError(message: "SnapTrade rejected the request. \(detail)")
            case 402:
                throw EngineError(
                    message: "A brokerage connection has expired. Reconnect it from Connections. \(detail)")
            case 429:
                throw EngineError(message: "SnapTrade is rate limiting requests. Wait a minute and sync again.")
            default:
                throw EngineError(message: "SnapTrade returned HTTP \(status) for \(path). \(detail)")
            }
        }
        return data
    }

    static func liveFetch(_ credentials: SnapTradeCredentials) -> Fetch {
        { path in
            let parts = path.split(separator: "?", maxSplits: 1).map(String.init)
            return try await send(
                credentials, path: parts[0], asUser: true, extraQuery: parts.count > 1 ? parts[1] : "")
        }
    }

    static func needsUser(_ credentials: SnapTradeCredentials) async throws -> Bool {
        if credentials.hasUser {
            return false
        }
        do {
            _ = try await send(credentials, path: "/accounts/all", asUser: false)
            return false
        } catch let error as EngineError where error.message.contains("userSecret") {
            return true
        }
    }

    static func withUser(_ credentials: SnapTradeCredentials) async throws -> SnapTradeCredentials {
        guard try await needsUser(credentials) else { return credentials }
        let body = "{\"userId\":\"\(appUserId)\"}"
        let data = try await send(credentials, path: "/snapTrade/registerUser", body: body, asUser: false)
        guard let object = try JSONSerialization.jsonObject(with: data) as? [String: Any],
            let userId = object["userId"] as? String, let userSecret = object["userSecret"] as? String
        else {
            throw EngineError(message: "SnapTrade did not return a user secret when registering this app.")
        }
        var updated = credentials
        updated.userId = userId
        updated.userSecret = userSecret
        guard updated.save() else {
            throw EngineError(message: "Could not save the SnapTrade user secret to the Keychain.")
        }
        return updated
    }

    static func connectionPortal(_ credentials: SnapTradeCredentials) async throws -> URL {
        guard credentials.hasUser else {
            return dashboard
        }
        let body = "{\"connectionType\":\"read\"}"
        let data = try await send(credentials, path: "/snapTrade/login", body: body, asUser: true)
        guard let object = try JSONSerialization.jsonObject(with: data) as? [String: Any],
            let link = object["redirectURI"] as? String, let url = URL(string: link)
        else {
            throw EngineError(message: "SnapTrade did not return a connection link.")
        }
        return url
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

    private static func balances(_ data: Data) throws -> (cash: Decimal, accountTotal: Decimal?) {
        let json = try JSONSerialization.jsonObject(with: data)
        var total = Decimal()
        var accountTotal: Decimal?
        if let object = json as? [String: Any] {
            if let entries = object["cash"] as? [[String: Any]] {
                for entry in entries where (entry["currency"] as? String ?? "USD") == "USD" {
                    total += decimal(entry["amount"]) ?? 0
                }
            }
            if let net = object["net_value"] as? [String: Any], (net["currency"] as? String ?? "USD") == "USD" {
                accountTotal = decimal(net["amount"])
            }
        } else if let entries = json as? [[String: Any]] {
            for entry in entries {
                total += decimal(entry["cash"]) ?? 0
            }
        }
        return (total, accountTotal)
    }

    static func suggestion(for account: SnapTradeAccount, among appAccounts: [String]) -> String? {
        if appAccounts.contains(account.name) {
            return account.name
        }
        if let cut = account.name.range(of: " ...") {
            let cleaned = String(account.name[..<cut.lowerBound])
            if appAccounts.contains(cleaned) {
                return cleaned
            }
        }
        return nil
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

    static func transactionsCSV(_ fetch: Fetch, from start: String, to end: String, mapping: [String: String])
        async throws -> (csv: String, count: Int, symbols: Set<String>)
    {
        let found = try await accounts(fetch)
        var lines = ["date,account,symbol,type,units,amount,description"]
        var symbols = Set<String>()
        for account in found where mapping[account.id] != ignored {
            let name = field(label(for: account, among: found, mapping: mapping))
            var offset = 0
            while true {
                let path = "/accounts/\(account.id)/transactions?startDate=\(start)&endDate=\(end)"
                    + "&offset=\(offset)&limit=1000"
                let json = try JSONSerialization.jsonObject(with: await fetch(path))
                let page: [[String: Any]]
                var total = 0
                if let object = json as? [String: Any], let data = object["data"] as? [[String: Any]] {
                    page = data
                    total = (object["pagination"] as? [String: Any])?["total"] as? Int ?? 0
                } else {
                    page = json as? [[String: Any]] ?? []
                }
                for entry in page {
                    let stamp = text(entry, ["date", "trade_date", "settlement_date"])
                    guard stamp.count >= 10 else { continue }
                    let (ticker, _) = symbol(entry)
                    if !ticker.isEmpty {
                        symbols.insert(ticker)
                    }
                    let units = decimal(entry["units"]).map { fixed($0, places: 4) } ?? ""
                    let amount = decimal(entry["amount"]).map { fixed($0, places: 2) } ?? ""
                    lines.append(
                        [
                            String(stamp.prefix(10)), name, field(ticker), field(text(entry, ["type"])), units,
                            amount, field(text(entry, ["description"])),
                        ].joined(separator: ","))
                }
                offset += page.count
                if page.isEmpty || offset >= total {
                    break
                }
            }
        }
        return (lines.joined(separator: "\n") + "\n", lines.count - 1, symbols)
    }

    static func positionsCSV(_ fetch: Fetch, date: String, mapping: [String: String]) async throws -> String {
        let found = try await accounts(fetch)
        guard !found.isEmpty else {
            throw EngineError(
                message: "SnapTrade has no investment accounts yet. Connect a brokerage in the SnapTrade dashboard.")
        }
        var lines = ["date,account,broker,symbol,description,shares,price,value,cost_basis,account_total"]
        for account in found where mapping[account.id] != ignored {
            let name = field(label(for: account, among: found, mapping: mapping))
            let broker = field(account.institution.isEmpty ? "SnapTrade" : account.institution)
            let balance = try balances(await fetch("/accounts/\(account.id)/balances/v2"))
            let reported = balance.accountTotal.map { fixed($0, places: 2) } ?? ""
            for position in try list(await fetch("/accounts/\(account.id)/positions/all")) {
                let (ticker, description) = symbol(position)
                guard !ticker.isEmpty, let units = decimal(position["units"]), units != 0,
                    let price = decimal(position["price"])
                else { continue }
                let cost = decimal(position["cost_basis"]).map { fixed($0 * units, places: 2) } ?? ""
                lines.append(
                    [
                        date, name, broker, field(ticker), field(description), fixed(units, places: 4),
                        fixed(price, places: 4), "", cost, reported,
                    ].joined(separator: ","))
            }
            if balance.cash != 0 {
                lines.append(
                    [date, name, broker, "CASH", "Cash", "", "", fixed(balance.cash, places: 2), "", reported]
                        .joined(separator: ","))
            }
        }
        return lines.joined(separator: "\n") + "\n"
    }
}
