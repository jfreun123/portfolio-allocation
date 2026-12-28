import AppKit
import SwiftUI

struct PortfolioApp: App {
    @StateObject private var store = Store(dataDirectory: Main.value(after: "--data"))

    init() {
        NSApplication.shared.setActivationPolicy(.regular)
        try? Engine.startLog()
        Engine.log("app: opened")
    }

    var body: some Scene {
        WindowGroup("Portfolio") {
            ContentView()
                .environmentObject(store)
                .onAppear {
                    store.load()
                    NSApplication.shared.activate(ignoringOtherApps: true)
                    store.autoSyncIfDue()
                }
                .onReceive(NotificationCenter.default.publisher(for: NSApplication.didBecomeActiveNotification)) { _ in
                    store.autoSyncIfDue()
                }
        }
        .commands {
            CommandGroup(replacing: .newItem) {}
            CommandGroup(replacing: .help) {
                Button("Show Log") { NSWorkspace.shared.activateFileViewerSelecting([Engine.logFile]) }
            }
        }
    }
}

@main
enum Main {
    static func value(after flag: String) -> String? {
        let arguments = CommandLine.arguments
        guard let index = arguments.firstIndex(of: flag), index + 1 < arguments.count else { return nil }
        return arguments[index + 1]
    }

    @MainActor
    static func renderScreens(_ overview: Overview, to directory: URL) throws {
        let screens: [(String, AnyView)] = [
            ("holdings", AnyView(HoldingsScreen(overview: overview, scrolls: false))),
            ("allocation", AnyView(AllocationScreen(overview: overview, scrolls: false))),
            ("pie", AnyView(AllocationScreen(overview: overview, scrolls: false, startsAsPie: true))),
            ("accuracy", AnyView(AccuracyScreen(overview: overview, scrolls: false))),
            ("setup", AnyView(SetupScreen(overview: overview, scrolls: false))),
            ("sources", AnyView(DataSourcesScreen(overview: overview, scrolls: false))),
            ("changes", AnyView(ChangesScreen(overview: overview, scrolls: false))),
        ]
        var all = screens
        if let review = try? Engine.years(dataDirectory: value(after: "--data") ?? "", account: "") {
            all.append(("years", AnyView(YearsScreen(review: review, scrolls: false))))
        }
        if let fixture = value(after: "--ynab-fixture"), let life = try? Engine.life(dataDirectory: value(after: "--data") ?? ""),
            let spending = ynabFixture(fixture)
        {
            all.append(
                ("ynab", AnyView(YnabReview(spending: spending, life: life, choices: .constant([:]), usesIncome: .constant(false)).padding(20))))
        }
        if let life = try? Engine.life(dataDirectory: value(after: "--data") ?? "") {
            all.append(("life", AnyView(LifeScreen(life: life, scrolls: false, opens: value(after: "--open") ?? "", showsBudget: true))))
            all.append(("actions", AnyView(ActionsScreen(life: life, scrolls: false))))
            all.append(("reasonable", AnyView(ReasonableScreen(life: life, scrolls: false, replaying: value(after: "--replay").flatMap(Int.init)))))
            let directory = value(after: "--data") ?? ""
            all.append(("track", AnyView(TrackScreen(life: life, report: try? Engine.tracks(dataDirectory: directory), scrolls: false))))
            all.append(("plans", AnyView(PlansScreen(life: life, plans: try? Engine.plans(dataDirectory: directory), scrolls: false))))
            all.append(("could-change", AnyView(CouldChangeScreen(life: life, scrolls: false))))
        }
        if let history = try? Engine.history(
            dataDirectory: value(after: "--data") ?? "", includeEstimates: CommandLine.arguments.contains("--weekly"))
        {
            all.append(("overtime", AnyView(OverTimeScreen(history: history, scrolls: false))))
            all.append(
                ("overtime-label", AnyView(OverTimeScreen(history: history, scrolls: false, startDimension: "Label"))))
            all.append(
                ("overtime-flows", AnyView(OverTimeScreen(history: history, scrolls: false, startDimension: "Flows"))))
            if let gains = try? Engine.gains(dataDirectory: value(after: "--data") ?? "") {
                for (name, file) in [("Year to date", "overtime-flows-ytd"), ("1 month", "overtime-flows-month")] {
                    if let period = gains.periods.first(where: { $0.name == name }),
                        let recent = try? Engine.history(
                            dataDirectory: value(after: "--data") ?? "",
                            includeEstimates: CommandLine.arguments.contains("--weekly"), from: period.from)
                    {
                        all.append(
                            (file, AnyView(
                                OverTimeScreen(
                                    history: history, flowHistory: recent, scrolls: false, startDimension: "Flows"))))
                    }
                }
                all.append(("gains", AnyView(GainsView(gains: gains).padding(24))))
                all.append(("gains-open", AnyView(GainsView(gains: gains, startsOpen: true).padding(24))))
            }
            if let first = history.dates.first,
                let swings = try? Engine.swings(dataDirectory: value(after: "--data") ?? "", from: first)
            {
                all.append(("swings", AnyView(SwingsTable(swings: swings, startsOpen: true).padding(24))))
            }
            if let monthly = try? Engine.contributions(dataDirectory: value(after: "--data") ?? "") {
                all.append(
                    ("monthly", AnyView(MonthlyInvestedView(contributions: monthly).padding(24))))
            }
        }
        let only = value(after: "--only")
        for (name, screen) in all where only == nil || only == name {
            Anchors.found = [:]
            let content = VStack(spacing: 0) {
                SummaryHeader(overview: overview)
                Divider()
                screen
            }
            .environmentObject(Store(dataDirectory: value(after: "--data")))
            .frame(width: CGFloat(Int(value(after: "--width") ?? "") ?? 1280), height: CGFloat(Int(value(after: "--height") ?? "") ?? 900), alignment: .top)
            .background(Color.white)
            .environment(\.colorScheme, .light)
            let renderer = ImageRenderer(content: content)
            renderer.scale = 1
            guard let image = renderer.nsImage, let tiff = image.tiffRepresentation,
                let bitmap = NSBitmapImageRep(data: tiff),
                let png = bitmap.representation(using: .png, properties: [:])
            else {
                throw EngineError(message: "Cannot render the \(name) screen.")
            }
            try png.write(to: directory.appendingPathComponent("\(name).png"))
            if Anchors.isOn {
                try JSONEncoder().encode(Anchors.found).write(to: directory.appendingPathComponent("\(name).json"))
            }
        }
    }

    @MainActor
    static func runHeadless() -> Int32 {
        do {
            let directory = value(after: "--data") ?? NSHomeDirectory() + "/portfolio/data"
            let overview = try Engine.overview(
                dataDirectory: directory, date: value(after: "--date") ?? "", from: value(after: "--from") ?? "")
            if let path = value(after: "--export-pdf") {
                let performance = Report.performance(overview, dataDirectory: directory)
                try Report.write(
                    overview, history: performance.history, gains: performance.gains, file: URL(fileURLWithPath: path))
                print("Wrote \(path)")
            }
            if let path = value(after: "--render-screens") {
                try renderScreens(overview, to: URL(fileURLWithPath: path))
                print("Rendered screens into \(path)")
            }
            return 0
        } catch {
            FileHandle.standardError.write(Data("error: \(error.localizedDescription)\n".utf8))
            return 1
        }
    }

    static func ynabFixture(_ directory: String) -> YnabSpending? {
        let done = DispatchSemaphore(value: 0)
        var found: YnabSpending?
        Task.detached {
            let fetch = Ynab.fixtureFetch(URL(fileURLWithPath: directory))
            do {
                let plan = try await Ynab.plans(fetch).first?.id ?? ""
                found = try await Ynab.spending(fetch, plan: plan, today: value(after: "--date") ?? Store.today())
            } catch {
                FileHandle.standardError.write(Data("error: \(error.localizedDescription)\n".utf8))
            }
            done.signal()
        }
        done.wait()
        return found
    }

    static func runSnapTradeCheck() async -> Int32 {
        let arguments = CommandLine.arguments
        if let index = arguments.firstIndex(of: "--snaptrade-sign"), index + 3 < arguments.count {
            print(
                SnapTrade.signature(
                    consumerKey: arguments[index + 1], path: arguments[index + 2], query: arguments[index + 3]))
            return 0
        }
        if arguments.contains("--snaptrade-status") {
            do {
                guard let saved = SnapTradeCredentials.load() else {
                    print("No SnapTrade keys in the Keychain.")
                    return 1
                }
                let credentials = try await SnapTrade.withUser(saved)
                let accounts = try await SnapTrade.accounts(SnapTrade.liveFetch(credentials))
                print("user registered: \(credentials.hasUser)")
                print("accounts: \(accounts.count)")
                for account in accounts {
                    print("  \(account.title)")
                }
                if let directory = value(after: "--snaptrade-csv") {
                    let overview = try Engine.overview(dataDirectory: directory, date: "")
                    let names = overview.accounts.map(\.name)
                    var mapping = SnapTrade.mapping
                    for account in accounts where mapping[account.id] == nil {
                        mapping[account.id] = SnapTrade.suggestion(for: account, among: names)
                    }
                    let csv = try await SnapTrade.positionsCSV(
                        SnapTrade.liveFetch(credentials), date: value(after: "--date") ?? "2026-01-01",
                        mapping: mapping)
                    try csv.write(
                        to: URL(fileURLWithPath: value(after: "--out") ?? "/dev/stdout"), atomically: false,
                        encoding: .utf8)
                }
                if arguments.contains("--open-portal") {
                    let url = try await SnapTrade.connectionPortal(credentials)
                    NSWorkspace.shared.open(url)
                    print("Opened the connection portal in the browser.")
                }
                return 0
            } catch {
                FileHandle.standardError.write(Data("error: \(error.localizedDescription)\n".utf8))
                return 1
            }
        }
        guard let directory = value(after: "--snaptrade-fixture") else { return 2 }
        do {
            let fetch = SnapTrade.fixtureFetch(URL(fileURLWithPath: directory))
            print(try await SnapTrade.positionsCSV(fetch, date: value(after: "--date") ?? "2026-01-01", mapping: [:]), terminator: "")
            return 0
        } catch {
            FileHandle.standardError.write(Data("error: \(error.localizedDescription)\n".utf8))
            return 1
        }
    }

    static func main() {
        let arguments = CommandLine.arguments
        if arguments.contains("--snaptrade-sign") || arguments.contains("--snaptrade-fixture")
            || arguments.contains("--snaptrade-status")
        {
            let done = DispatchSemaphore(value: 0)
            var status: Int32 = 0
            Task.detached {
                status = await runSnapTradeCheck()
                done.signal()
            }
            done.wait()
            exit(status)
        }
        if arguments.contains("--fetch-benchmarks") {
            let done = DispatchSemaphore(value: 0)
            var status: Int32 = 0
            Task.detached {
                let directory = value(after: "--data") ?? NSHomeDirectory() + "/portfolio/data"
                let funds = await Prices.benchmarksCSV(from: value(after: "--from") ?? "2025-12-26")
                let file = URL(fileURLWithPath: directory).appendingPathComponent("history/benchmarks.csv")
                if funds.missing.isEmpty, (try? funds.csv.write(to: file, atomically: true, encoding: .utf8)) != nil {
                    print("Wrote \(file.path)")
                } else {
                    print("Could not fetch: \(funds.missing.joined(separator: ", "))")
                    status = 1
                }
                done.signal()
            }
            done.wait()
            exit(status)
        }
        if arguments.contains("--export-pdf") || arguments.contains("--render-screens") {
            let status = MainActor.assumeIsolated { runHeadless() }
            exit(status)
        }
        UserDefaults.standard.register(defaults: ["NSInitialToolTipDelay": 250])
        PortfolioApp.main()
    }
}
