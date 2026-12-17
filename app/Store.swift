import AppKit
import SwiftUI

@MainActor
final class Store: ObservableObject {
    @Published var dataDirectory: String
    @Published var overview: Overview?
    @Published var errorMessage: String?
    @Published var notice: String?
    @Published var pdfURL: URL?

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
            notice = lines.joined(separator: "\n")
            load(date: result.date)
        } catch {
            notice = "Import failed: \(error.localizedDescription)"
        }
    }

    func explain(_ item: ReconcileItem, reason: String, amount: String, note: String) -> String? {
        guard let date = overview?.date else { return "No snapshot is loaded." }
        do {
            try Engine.addExplanation(
                dataDirectory: dataDirectory, date: date, account: item.account, symbol: item.symbol,
                reason: reason, amount: amount, note: note)
            reload()
            return nil
        } catch {
            return error.localizedDescription
        }
    }
}
