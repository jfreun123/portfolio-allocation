import AppKit
import SwiftUI

@MainActor
final class Store: ObservableObject {
    @Published var dataDirectory: String
    @Published var overview: Overview?
    @Published var errorMessage: String?
    @Published var notice: String?
    @Published var pdfURL: URL?
    @Published var history: History?
    @Published var flowHistory: History?
    @Published var risk: Risk?
    @Published var swings: Swings?
    @Published var yearReview: YearReview?
    @Published var life: Life?
    @Published var plans: [PlanSummary]?
    @Published var tracks: Tracks?
    @Published var yearAccount = UserDefaults.standard.string(forKey: "yearAccount") ?? "" {
        didSet {
            UserDefaults.standard.set(yearAccount, forKey: "yearAccount")
            loadYears()
        }
    }
    @Published var flowPeriod = "1 year" {
        didSet { loadFlowHistory() }
    }
    @Published var contributions: Contributions?
    @Published var gains: Gains?
    @Published var isBuildingHistory = false
    @Published var weeklyResult: WeeklyResult?
    @Published var showsWeekly = UserDefaults.standard.bool(forKey: "weeklyDetail") {
        didSet {
            UserDefaults.standard.set(showsWeekly, forKey: "weeklyDetail")
            history = try? Engine.history(dataDirectory: dataDirectory, includeEstimates: showsWeekly)
            loadFlowHistory()
        }
    }
    @Published var compareFrom = ""
    @Published var screen: Screen? = .holdings
    @Published var showsConnections = false
    var openedDecision = ""

    func show(decision: String) {
        openedDecision = decision
        screen = .want
    }
    @Published var isSyncing = false

    private static let directoryKey = "dataDirectory"

    init(dataDirectory: String? = nil) {
        let saved = UserDefaults.standard.string(forKey: Store.directoryKey)
        self.dataDirectory = dataDirectory ?? saved ?? NSHomeDirectory() + "/portfolio/data"
    }

    func load(date: String = "", from: String = "") {
        do {
            let loaded = try Engine.overview(dataDirectory: dataDirectory, date: date, from: from)
            overview = loaded
            compareFrom = from
            history = try? Engine.history(dataDirectory: dataDirectory, includeEstimates: showsWeekly)
            contributions = try? Engine.contributions(dataDirectory: dataDirectory)
            gains = try? Engine.gains(dataDirectory: dataDirectory)
            loadFlowHistory()
            loadYears()
            errorMessage = nil
            let performance = Report.performance(loaded, dataDirectory: dataDirectory)
            pdfURL = try? Report.write(
                loaded, history: performance.history, gains: performance.gains,
                to: FileManager.default.temporaryDirectory)
        } catch {
            overview = nil
            pdfURL = nil
            errorMessage = error.localizedDescription
        }
    }

    private func loadFlowHistory() {
        let period = gains?.periods.first { $0.name == flowPeriod }
        flowHistory = period.flatMap {
            try? Engine.history(dataDirectory: dataDirectory, includeEstimates: showsWeekly, from: $0.from)
        }
        let weekly = showsWeekly
            ? flowHistory ?? history
            : try? Engine.history(dataDirectory: dataDirectory, includeEstimates: true, from: period?.from ?? "")
        risk = weekly?.risk
        swings = weekly?.dates.first.flatMap { try? Engine.swings(dataDirectory: dataDirectory, from: $0) }
    }

    func reload() {
        load(date: overview?.date ?? "", from: compareFrom)
    }

    func compare(from: String) {
        guard let overview else { return }
        load(date: overview.date, from: from == overview.defaultFrom ? "" : from)
    }

    func chooseDataDirectory() {
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.prompt = "Use Folder"
        panel.message = "Choose the folder that holds accounts.csv, categories.csv and snapshots."
        guard panel.runModal() == .OK, let url = panel.url else { return }
        dataDirectory = url.path
        UserDefaults.standard.set(url.path, forKey: Store.directoryKey)
        notice = nil
        load()
    }

    func importFile(_ url: URL) {
        do {
            let result = try Engine.importFile(dataDirectory: dataDirectory, path: url.path)
            var lines = [
                "Imported \(result.accountCount) \(result.source) account"
                    + (result.accountCount == 1 ? "" : "s") + " as of \(result.date)."
            ]
            if !result.merged, !result.carriedForward.isEmpty {
                lines.append(
                    "Carried forward unchanged from \(result.baseDate): "
                        + result.carriedForward.joined(separator: ", ") + ".")
            }
            lines.append(contentsOf: result.warnings.map { "Warning: \($0)" })
            if !result.addedAccounts.isEmpty {
                lines.append(
                    "New accounts added with an unknown tax type (set it in accounts.csv): "
                        + result.addedAccounts.joined(separator: ", ") + ".")
            }
            if !result.renamed.isEmpty {
                lines.append("Ticker change recognised: " + result.renamed.joined(separator: ", ") + ".")
            }
            if !result.addedSecurities.isEmpty {
                lines.append(
                    "New symbols filed as Uncategorized (set a category in securities.csv): "
                        + result.addedSecurities.joined(separator: ", ") + ".")
            }
            notice = lines.joined(separator: "\n")
            load(date: result.date)
            copyToExtraBackup()
            if overview?.diff != nil {
                screen = .changes
            }
        } catch {
            notice = "Import failed: \(error.localizedDescription)"
        }
    }

    private static let autoSyncKey = "autoSync"
    private static let lastAutoSyncKey = "lastAutoSyncDate"

    nonisolated static func today() -> String {
        let formatter = DateFormatter()
        formatter.dateFormat = "yyyy-MM-dd"
        formatter.locale = Locale(identifier: "en_US_POSIX")
        return formatter.string(from: Date())
    }

    func autoSyncIfDue() {
        let defaults = UserDefaults.standard
        let isEnabled = defaults.object(forKey: Store.autoSyncKey) as? Bool ?? true
        let today = Store.today()
        guard isEnabled, !isSyncing, !SnapTrade.mapping.isEmpty,
            defaults.string(forKey: Store.lastAutoSyncKey) != today, SnapTradeCredentials.load() != nil
        else { return }
        defaults.set(today, forKey: Store.lastAutoSyncKey)
        sync(isAutomatic: true)
    }

    static let backupKey = "backupDirectory"

    var backupDirectory: String {
        UserDefaults.standard.string(forKey: Store.backupKey) ?? ""
    }

    private func loadYears(onlyLife: Bool = false) {
        do {
            if !onlyLife { yearReview = try Engine.years(dataDirectory: dataDirectory, account: yearAccount) }
            life = try Engine.life(dataDirectory: dataDirectory)
        } catch {
            notice = "Could not read the yearly review or your plan: \(error.localizedDescription)"
        }
    }

    @discardableResult
    private func change(_ what: String, onlyLife: Bool = false, _ action: () throws -> Void) -> Bool {
        do {
            try action()
            if notice != nil { notice = nil }
            loadYears(onlyLife: onlyLife)
            return true
        } catch {
            notice = "Could not change \(what): \(error.localizedDescription)"
            return false
        }
    }

    func setYear(_ year: Int, field: String, value: String) {
        change("that figure") {
            try Engine.setYear(dataDirectory: dataDirectory, year: year, field: field, value: value)
        }
    }

    func setLife(_ kind: String, _ name: String, _ item: String, _ value: String) {
        change("that", onlyLife: true) {
            try Engine.setLife(dataDirectory: dataDirectory, kind: kind, name: name, item: item, value: value)
        }
    }

    func setLife(_ kind: String, _ name: String, _ values: [(item: String, value: String)]) {
        change("that", onlyLife: true) {
            for (item, value) in values {
                try Engine.setLife(dataDirectory: dataDirectory, kind: kind, name: name, item: item, value: value)
            }
        }
    }

    func loadPlans() {
        do {
            plans = try Engine.plans(dataDirectory: dataDirectory)
        } catch {
            plans = []
            notice = "Could not compare your plans: \(error.localizedDescription)"
        }
    }

    func replay(from year: Int) -> [ReplayYear] {
        do {
            return try Engine.replay(dataDirectory: dataDirectory, from: year)
        } catch {
            notice = "Could not replay \(year): \(error.localizedDescription)"
            return []
        }
    }

    func loadTracks() {
        do {
            tracks = try Engine.tracks(dataDirectory: dataDirectory)
        } catch {
            tracks = Tracks(tracks: [])
            notice = "Could not compare your plan with your history: \(error.localizedDescription)"
        }
    }

    func savePlan(_ name: String) {
        if change("that plan", onlyLife: true, { try Engine.savePlan(dataDirectory: dataDirectory, name: name) }) { loadPlans() }
    }

    func usePlan(_ name: String) {
        guard change("your plan", onlyLife: true, { try Engine.usePlan(dataDirectory: dataDirectory, name: name) }) else { return }
        loadPlans()
        notice = "You switched to “\(name)”. The plan you had is saved as “Before switching”."
    }

    func deletePlan(_ name: String) {
        if change("that plan", onlyLife: true, { try Engine.deletePlan(dataDirectory: dataDirectory, name: name) }) { loadPlans() }
    }

    func setBirthDate(_ date: String) {
        change("the date of birth") { try Engine.setBirthDate(dataDirectory: dataDirectory, date: date) }
    }

    func setBudget(_ lines: [(line: String, yearly: Int)], pay: Int?) -> Bool {
        change("the budget") {
            var values = lines.map { ("expense:\($0.line)", $0.yearly) }
            if let pay {
                values.append(("pay", pay))
                try Engine.setLife(dataDirectory: dataDirectory, kind: "base", name: "", item: "comp", value: "")
            }
            for (item, cents) in values {
                try Engine.setLife(
                    dataDirectory: dataDirectory, kind: "default", name: "", item: item,
                    value: String(format: "%d.%02d", cents / 100, cents % 100))
                try Engine.setLife(dataDirectory: dataDirectory, kind: "base", name: "", item: item, value: "")
            }
        }
    }

    func addDecision(_ template: String) -> String? {
        let base = template == "Something else" ? "New decision" : template
        let taken = life?.decisions.map(\.name) ?? []
        var name = base
        var number = 2
        while taken.contains(name) {
            name = "\(base) \(number)"
            number += 1
        }
        let isAdded = change("the decisions") {
            try Engine.addDecision(dataDirectory: dataDirectory, template: template, name: name)
        }
        return isAdded ? name : nil
    }

    func renameDecision(_ name: String, to new: String) -> Bool {
        change("the name") { try Engine.renameDecision(dataDirectory: dataDirectory, from: name, to: new) }
    }

    func deleteDecision(_ name: String) {
        change("that") { try Engine.deleteDecision(dataDirectory: dataDirectory, name: name) }
    }

    func setCategory(symbol: String, category: String) {
        do {
            try Engine.setCategory(dataDirectory: dataDirectory, symbol: symbol, category: category)
            reload()
        } catch {
            notice = "Could not change the label: \(error.localizedDescription)"
        }
    }

    func setTaxType(account: String, taxType: String) {
        do {
            try Engine.setTaxType(dataDirectory: dataDirectory, account: account, taxType: taxType)
            reload()
        } catch {
            notice = "Could not change the tax type: \(error.localizedDescription)"
        }
    }

    func chooseBackupDirectory() {
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.canCreateDirectories = true
        panel.prompt = "Back Up Here"
        panel.message = "Choose a folder for a second copy of every backup, such as one in iCloud Drive."
        guard panel.runModal() == .OK, let url = panel.url else { return }
        UserDefaults.standard.set(url.path, forKey: Store.backupKey)
        backUpNow()
    }

    func stopExtraBackups() {
        UserDefaults.standard.removeObject(forKey: Store.backupKey)
        objectWillChange.send()
    }

    func backUpNow() {
        do {
            let path = try Engine.backup(dataDirectory: dataDirectory, destination: backupDirectory)
            notice = "Backed up to \(path)"
        } catch {
            notice = "Backup failed: \(error.localizedDescription)"
        }
    }

    private func copyToExtraBackup() {
        guard !backupDirectory.isEmpty else { return }
        do {
            _ = try Engine.backup(dataDirectory: dataDirectory, destination: backupDirectory)
        } catch {
            notice = (notice.map { $0 + "\n" } ?? "") + "The extra backup failed: \(error.localizedDescription)"
        }
    }

    func buildWeeklyHistory() {
        guard let credentials = SnapTradeCredentials.load(), let overview else {
            showsConnections = true
            return
        }
        let mapping = SnapTrade.mapping
        let directory = dataDirectory
        let calendar = Calendar.current
        let formatter = DateFormatter()
        formatter.dateFormat = "yyyy-MM-dd"
        formatter.locale = Locale(identifier: "en_US_POSIX")
        let today = Date()
        let yearAgo = calendar.date(byAdding: .year, value: -1, to: today) ?? today
        let start = formatter.string(from: yearAgo)
        let fetchStart = formatter.string(from: calendar.date(byAdding: .day, value: -7, to: yearAgo) ?? yearAgo)
        var symbols = Set<String>()
        for account in overview.accounts {
            for holding in account.holdings where holding.symbol != "CASH" {
                symbols.insert(holding.symbol)
            }
        }
        isBuildingHistory = true
        Task {
            do {
                let folder = URL(fileURLWithPath: directory).appendingPathComponent("history")
                try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
                let transactions = try await SnapTrade.transactionsCSV(
                    SnapTrade.liveFetch(credentials), from: fetchStart, to: formatter.string(from: today),
                    mapping: mapping)
                let fetched = FileManager.default.temporaryDirectory
                    .appendingPathComponent("transactions-\(UUID().uuidString).csv")
                defer { try? FileManager.default.removeItem(at: fetched) }
                try transactions.csv.write(to: fetched, atomically: true, encoding: .utf8)
                let merged = try Engine.mergeTransactions(dataDirectory: directory, fetched: fetched.path)
                let weeks = (try? FileManager.default.contentsOfDirectory(atPath: directory + "/estimates")) ?? []
                let firstWeek = weeks.filter { $0.hasSuffix(".csv") }.min().map { String($0.dropLast(4)) }
                let earliest = [start, merged.first, firstWeek ?? ""].filter { !$0.isEmpty }.min() ?? start
                let priceFile = folder.appendingPathComponent("prices.csv")
                let prices = await Prices.csv(for: Array(symbols.union(merged.symbols)), from: earliest)
                try Prices.keeping(prices.missing, of: priceFile, in: prices.csv)
                    .write(to: priceFile, atomically: true, encoding: .utf8)
                let fundFile = folder.appendingPathComponent("benchmarks.csv")
                let funds = await Prices.benchmarksCSV(from: earliest)
                try Prices.keeping(funds.missing, of: fundFile, in: funds.csv)
                    .write(to: fundFile, atomically: true, encoding: .utf8)
                weeklyResult = try Engine.buildEstimates(dataDirectory: directory, start: earliest)
                showsWeekly = true
                reload()
            } catch {
                notice = "Could not build the weekly history: \(error.localizedDescription)"
            }
            isBuildingHistory = false
        }
    }

    func sync(isAutomatic: Bool = false) {
        guard let credentials = SnapTradeCredentials.load() else {
            showsConnections = true
            return
        }
        let mapping = SnapTrade.mapping
        isSyncing = true
        Task {
            do {
                let fetch = SnapTrade.liveFetch(credentials)
                let accounts = try await SnapTrade.accounts(fetch)
                if accounts.contains(where: { (mapping[$0.id] ?? "").isEmpty }) {
                    isSyncing = false
                    if isAutomatic {
                        notice = "Automatic sync skipped: SnapTrade reports an account that is not matched yet. "
                            + "Open Connections to match it."
                    } else {
                        showsConnections = true
                    }
                    return
                }
                let date = Store.today()
                let csv = try await SnapTrade.positionsCSV(fetch, date: date, mapping: mapping)
                let file = FileManager.default.temporaryDirectory.appendingPathComponent("snaptrade-\(date).csv")
                try csv.write(to: file, atomically: true, encoding: .utf8)
                importFile(file)
                try? FileManager.default.removeItem(at: file)
                let history = URL(fileURLWithPath: dataDirectory).appendingPathComponent("history/transactions.csv")
                if FileManager.default.fileExists(atPath: history.path) {
                    buildWeeklyHistory()
                }
            } catch {
                notice = (isAutomatic ? "Automatic sync failed: " : "Sync failed: ") + error.localizedDescription
            }
            isSyncing = false
        }
    }

    func review(_ item: ReviewItem, event: String, note: String) {
        guard let date = overview?.date else { return }
        do {
            try Engine.review(
                dataDirectory: dataDirectory, date: date, account: "", symbol: item.symbol, event: event, note: note)
            reload()
        } catch {
            notice = "Could not save the review: \(error.localizedDescription)"
        }
    }

    func confirmAll(event: String) {
        guard let date = overview?.date, let items = overview?.reconcile?.items else { return }
        do {
            for item in items where !item.reviewed && item.event == event {
                try Engine.review(
                    dataDirectory: dataDirectory, date: date, account: "", symbol: item.symbol, event: event,
                    note: item.note)
            }
        } catch {
            notice = "Could not save the review: \(error.localizedDescription)"
        }
        reload()
    }
}
