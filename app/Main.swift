import AppKit
import SwiftUI

struct PortfolioApp: App {
    @StateObject private var store = Store(dataDirectory: Main.value(after: "--data"))

    init() {
        NSApplication.shared.setActivationPolicy(.regular)
    }

    var body: some Scene {
        WindowGroup("Portfolio") {
            ContentView()
                .environmentObject(store)
                .onAppear {
                    store.load()
                    NSApplication.shared.activate(ignoringOtherApps: true)
                }
        }
        .commands {
            CommandGroup(replacing: .newItem) {}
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
            ("changes", AnyView(ChangesScreen(overview: overview, scrolls: false))),
        ]
        for (name, screen) in screens {
            let content = VStack(spacing: 0) {
                SummaryHeader(overview: overview)
                Divider()
                screen
            }
            .frame(width: 1000, height: 1500, alignment: .top)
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
        }
    }

    @MainActor
    static func runHeadless() -> Int32 {
        do {
            let directory = value(after: "--data") ?? NSHomeDirectory() + "/portfolio/data"
            let overview = try Engine.overview(dataDirectory: directory, date: value(after: "--date") ?? "")
            if let path = value(after: "--export-pdf") {
                try Report.write(overview, file: URL(fileURLWithPath: path))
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

    static func main() {
        let arguments = CommandLine.arguments
        if arguments.contains("--export-pdf") || arguments.contains("--render-screens") {
            let status = MainActor.assumeIsolated { runHeadless() }
            exit(status)
        }
        PortfolioApp.main()
    }
}
