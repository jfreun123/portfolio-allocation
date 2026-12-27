import Foundation

struct YnabPlan: Identifiable, Hashable {
    let id: String
    let name: String
}

struct YnabCategory: Identifiable {
    let id: String
    let group: String
    let name: String
    var cents: Int
}

struct YnabSpending {
    let months: [String]
    let income: Int
    let categories: [YnabCategory]

    func yearly(_ cents: Int) -> Int {
        months.isEmpty ? 0 : Int((Double(cents) * 12 / Double(months.count)).rounded())
    }
}

enum Ynab {
    typealias Fetch = (String) async throws -> Data

    static let tokenPage = URL(string: "https://app.ynab.com/settings/developer")!
    static let notSpending = "none"
    static let ownLine = "own"
    private static let host = "https://api.ynab.com/v1"
    private static let tokenItem = "ynab-token"
    private static let choicesKey = "ynabChoices"
    private static let contentsKey = "ynabContents"
    private static let monthsAveraged = 12
    private static let smallestOwnLine = 2_500
    private static let session = URLSession(configuration: .ephemeral)

    static var token: String? {
        get { Keychain.read(tokenItem) }
        set {
            if let newValue, !newValue.isEmpty {
                Keychain.write(tokenItem, newValue)
            } else {
                Keychain.delete(tokenItem)
            }
        }
    }

    static var choices: [String: String] {
        get { UserDefaults.standard.dictionary(forKey: choicesKey) as? [String: String] ?? [:] }
        set { UserDefaults.standard.set(newValue, forKey: choicesKey) }
    }

    static var savedContents: [String: String] {
        get { UserDefaults.standard.dictionary(forKey: contentsKey) as? [String: String] ?? [:] }
        set { UserDefaults.standard.set(newValue, forKey: contentsKey) }
    }

    static func liveFetch(_ token: String) -> Fetch {
        { path in
            guard let url = URL(string: host + path) else {
                throw EngineError(message: "YNAB: cannot build a request.")
            }
            var request = URLRequest(url: url)
            request.httpMethod = "GET"
            request.setValue("Bearer \(token)", forHTTPHeaderField: "Authorization")
            request.setValue("application/json", forHTTPHeaderField: "Accept")
            let (data, response) = try await session.data(for: request)
            switch (response as? HTTPURLResponse)?.statusCode ?? 0 {
            case 200: return data
            case 401: throw EngineError(message: "YNAB did not accept that token. Create a new one and paste it here.")
            case 403: throw EngineError(message: "YNAB says this subscription or trial has ended.")
            case 429: throw EngineError(message: "YNAB allows 200 requests an hour. Try again later.")
            case let status: throw EngineError(message: "YNAB returned an error (HTTP \(status)). Try again later.")
            }
        }
    }

    static func fixtureFetch(_ directory: URL) -> Fetch {
        { path in
            let name = path.split(separator: "/").joined(separator: "_") + ".json"
            return try Data(contentsOf: directory.appendingPathComponent(name))
        }
    }

    private struct Reply<Content: Decodable>: Decodable { let data: Content }

    private struct Plans: Decodable {
        struct Plan: Decodable {
            let id: String
            let name: String
            let lastModifiedOn: String?
        }
        let plans: [Plan]
    }

    private struct Months: Decodable {
        struct Month: Decodable {
            let month: String
            let income: Int
            let deleted: Bool
        }
        let months: [Month]
    }

    private struct MonthDetail: Decodable {
        struct Category: Decodable {
            let id: String
            let categoryGroupName: String?
            let name: String
            let activity: Int
            let deleted: Bool
        }
        struct Month: Decodable { let categories: [Category] }
        let month: Month
    }

    private static func decode<Content: Decodable>(_ data: Data) throws -> Content {
        let decoder = JSONDecoder()
        decoder.keyDecodingStrategy = .convertFromSnakeCase
        guard let reply = try? decoder.decode(Reply<Content>.self, from: data) else {
            throw EngineError(message: "YNAB sent something this app does not understand.")
        }
        return reply.data
    }

    static func plans(_ fetch: Fetch) async throws -> [YnabPlan] {
        let found: Plans = try decode(try await fetch("/plans"))
        return found.plans.sorted { ($0.lastModifiedOn ?? "") > ($1.lastModifiedOn ?? "") }
            .map { YnabPlan(id: $0.id, name: $0.name) }
    }

    static func spending(_ fetch: Fetch, plan: String, today: String) async throws -> YnabSpending {
        let listed: Months = try decode(try await fetch("/plans/\(plan)/months"))
        let current = String(today.prefix(7))
        let finished = listed.months.filter { !$0.deleted && $0.month.prefix(7) < current }.sorted { $0.month < $1.month }
        let used = finished.dropFirst(finished.count > 1 ? 1 : 0).suffix(monthsAveraged)
        guard !used.isEmpty else {
            throw EngineError(message: "This YNAB plan has no finished month yet.")
        }
        var income = 0
        var spent: [String: YnabCategory] = [:]
        for month in used {
            income += month.income
            let detail: MonthDetail = try decode(try await fetch("/plans/\(plan)/months/\(month.month)"))
            for category in detail.month.categories where !category.deleted {
                let group = category.categoryGroupName ?? ""
                if group == "Credit Card Payments" || category.name.hasPrefix("Inflow:") {
                    continue
                }
                spent[
                    category.id, default: YnabCategory(id: category.id, group: group, name: category.name, cents: 0)
                ].cents -= category.activity
            }
        }
        let categories = spent.values.compactMap { category in
            var category = category
            category.cents = Int((Double(category.cents) / 10).rounded())
            return category.cents == 0 ? nil : category
        }
        return YnabSpending(
            months: used.map(\.month), income: Int((Double(income) / 10).rounded()),
            categories: categories.sorted { ($0.cents, $1.name) > ($1.cents, $0.name) })
    }

    private static let savingWords = ["invest", "saving", "brokerage", "401", "ira", "roth", "schwab", "fidelity", "emergency", "net worth"]
    private static let lineWords: [(line: [String], category: [String])] = [
        (["rent", "owning", "housing"], ["rent", "mortgage", "hoa", "housing"]),
        (["utilities"], ["utilities", "utility", "electric", "electricity", "gas", "water", "internet", "wifi", "phone"]),
        (["groceries"], ["grocery", "groceries"]),
        (["dining"], ["dining", "restaurant", "restaurants", "takeout", "coffee", "eating"]),
        (["vacation"], ["vacation", "vacations", "travel", "trip", "trips", "flights", "hotel"]),
        (["education", "daycare"], ["education", "daycare", "tuition", "school", "childcare"]),
        (["health"], ["health", "medical", "doctor", "dental", "dentist", "pharmacy", "therapy", "vision"]),
        (["cleaning"], ["cleaning", "cleaner"]),
        (["gym"], ["gym", "fitness"]),
        (["cat", "pet"], ["cat", "pet", "pets", "vet"]),
        (["subscriptions"], ["subscription", "subscriptions", "streaming", "software"]),
        (["activities"], ["activity", "activities", "entertainment", "hobbies", "hobby", "concerts", "movies", "fun"]),
        (["clothes"], ["clothes", "clothing", "shoes"]),
        (["home"], ["home", "household", "furniture", "furnishings", "supplies", "laundry", "moving", "repairs"]),
        (["shopping"], ["shopping", "amazon", "electronics", "tech", "stuff"]),
        (["personal"], ["personal", "haircut", "haircuts", "barber", "beauty", "toiletries", "grooming"]),
        (["insurance"], ["insurance"]),
        (["learning"], ["learning", "books", "book", "courses", "course", "classes"]),
        (["fees"], ["fees", "fee", "taxes", "tax", "interest", "legal"]),
        (["transportation"], ["transportation", "transport", "transit", "subway", "mta", "taxi", "taxis", "uber", "lyft", "bike", "car", "parking"]),
        (["gifts"], ["gift", "gifts", "donation", "donations", "charity"]),
    ]
    private static let extraLines = [
        "Transportation", "Subscriptions", "Activities", "Shopping", "Clothes", "Home supplies", "Personal care", "Gifts", "Insurance",
        "Learning", "Fees and taxes",
    ]
    private static let otherLine = "Everything else"

    static func offeredLines(_ existing: [String]) -> [String] {
        let known = Set(existing.map { $0.lowercased() })
        let added = extraLines.filter { !known.contains($0.lowercased()) }
        return existing.filter { $0 != otherLine } + added + existing.filter { $0 == otherLine }
    }

    private static func match(_ words: Set<String>, _ lines: [String]) -> String? {
        for entry in lineWords where !words.isDisjoint(with: entry.category) {
            if let line = lines.first(where: { !self.words($0).isDisjoint(with: entry.line) }) { return "line:" + line }
        }
        return nil
    }

    private static func words(_ text: String) -> Set<String> {
        Set(text.lowercased().split { !$0.isLetter && !$0.isNumber }.map(String.init))
    }

    static func suggestion(for category: YnabCategory, in spending: YnabSpending, lines: [String]) -> String {
        let name = words(category.name)
        if let same = lines.first(where: { $0.lowercased() == category.name.lowercased() }) {
            return "line:" + same
        }
        let everything = name.union(words(category.group))
        if savingWords.contains(where: { word in everything.contains { $0 == word || (word.count > 4 && $0.hasPrefix(word)) } }) {
            return notSpending
        }
        if let line = match(name, lines) ?? match(words(category.group), lines) { return line }
        if spending.yearly(category.cents) >= smallestOwnLine * 12 {
            return ownLine
        }
        return lines.first { $0 == otherLine }.map { "line:" + $0 } ?? ownLine
    }

    static func line(for category: YnabCategory, in spending: YnabSpending, choices: [String: String], lines: [String])
        -> String?
    {
        let choice = choices[category.id] ?? suggestion(for: category, in: spending, lines: lines)
        if choice == ownLine {
            return category.name
        }
        return choice.hasPrefix("line:") ? String(choice.dropFirst(5)) : nil
    }

    static func contents(_ spending: YnabSpending, choices: [String: String], existing: [String]) -> [String: String] {
        let lines = offeredLines(existing)
        var found: [String: [String]] = [:]
        for category in spending.categories {
            guard let line = line(for: category, in: spending, choices: choices, lines: lines) else { continue }
            found[line, default: []].append("\(category.name) \(LifeText.perMonth(spending.yearly(category.cents)))")
        }
        return found.mapValues { $0.joined(separator: ", ") }
    }

    static func budget(_ spending: YnabSpending, choices: [String: String], existing: [String]) -> [(line: String, yearly: Int)] {
        let lines = offeredLines(existing)
        var totals: [String: Int] = [:]
        for category in spending.categories {
            if let line = line(for: category, in: spending, choices: choices, lines: lines) {
                totals[line, default: 0] += category.cents
            }
        }
        let own = totals.keys.filter { !lines.contains($0) }.sorted()
        let used = lines.filter { existing.contains($0) || (totals[$0] ?? 0) > 0 }
        return (used + own).map { ($0, max(spending.yearly(totals[$0] ?? 0), 0)) }
    }
}
