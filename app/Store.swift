import AppKit
import SwiftUI

@MainActor
final class Store: ObservableObject {
    @Published var dataDirectory: String
    @Published var overview: Overview?
    @Published var errorMessage: String?
    @Published var notice: String?
    @Published var pdfURL: URL?
    @Published var screen: Screen? = .holdings
    @Published var showsConnections = false
    @Published var isSyncing = false

    private static let directoryKey = "dataDirectory"

    init(dataDirectory: String? = nil) {
        let saved = UserDefaults.standard.string(forKey: Store.directoryKey)
        self.dataDirectory = dataDirectory ?? saved ?? NSHomeDirectory() + "/portfolio/data"
    }

    func load(date: String = "") {
        do {
            let loaded = try Engine.overview(dataDirectory: dataDirectory, date: date)
            overview = loaded
            errorMessage = nil
            pdfURL = try? Report.write(loaded, to: FileManager.default.temporaryDirectory)
        } catch {
            overview = nil
            pdfURL = nil
            errorMessage = error.localizedDescription
        }
    }

    func reload() {
        load(date: overview?.date ?? "")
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
            if !result.addedSecurities.isEmpty {
                lines.append(
                    "New symbols filed as Uncategorized (set a category in securities.csv): "
                        + result.addedSecurities.joined(separator: ", ") + ".")
            }
            notice = lines.joined(separator: "\n")
            load(date: result.date)
            if overview?.diff != nil {
                screen = .changes
            }
        } catch {
            notice = "Import failed: \(error.localizedDescription)"
        }
    }

    func sync() {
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
                    showsConnections = true
                    return
                }
                let formatter = DateFormatter()
                formatter.dateFormat = "yyyy-MM-dd"
                formatter.locale = Locale(identifier: "en_US_POSIX")
                let date = formatter.string(from: Date())
                let csv = try await SnapTrade.positionsCSV(fetch, date: date, mapping: mapping)
                let file = FileManager.default.temporaryDirectory.appendingPathComponent("snaptrade-\(date).csv")
                try csv.write(to: file, atomically: true, encoding: .utf8)
                importFile(file)
                try? FileManager.default.removeItem(at: file)
            } catch {
                notice = "Sync failed: \(error.localizedDescription)"
            }
            isSyncing = false
        }
    }

    func review(_ item: ReviewItem, event: String, note: String) {
        guard let date = overview?.date else { return }
        do {
            try Engine.review(
                dataDirectory: dataDirectory, date: date, account: item.account, symbol: item.symbol, event: event,
                note: note)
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
                    dataDirectory: dataDirectory, date: date, account: item.account, symbol: item.symbol,
                    event: event, note: item.note)
            }
        } catch {
            notice = "Could not save the review: \(error.localizedDescription)"
        }
        reload()
    }
}
