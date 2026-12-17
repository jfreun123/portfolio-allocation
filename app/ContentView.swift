import SwiftUI
import UniformTypeIdentifiers

enum Screen: String, CaseIterable, Identifiable {
    case holdings
    case allocation
    case changes

    var id: String { rawValue }

    var title: String {
        switch self {
        case .holdings: return "Holdings"
        case .allocation: return "Allocation"
        case .changes: return "Changes"
        }
    }

    var icon: String {
        switch self {
        case .holdings: return "list.bullet.rectangle"
        case .allocation: return "chart.bar.xaxis"
        case .changes: return "arrow.left.arrow.right"
        }
    }
}

struct ContentView: View {
    @EnvironmentObject private var store: Store
    @State private var isImporting = false

    private var selectedDate: Binding<String> {
        Binding(
            get: { store.overview?.date ?? "" },
            set: { store.load(date: $0) }
        )
    }

    var body: some View {
        NavigationSplitView {
            List(Screen.allCases, selection: $store.screen) { item in
                Label(item.title, systemImage: item.icon).tag(item)
            }
            .navigationSplitViewColumnWidth(170)
        } detail: {
            VStack(spacing: 0) {
                if let notice = store.notice {
                    HStack(alignment: .top) {
                        Text(notice).textSelection(.enabled)
                        Spacer()
                        Button("Dismiss") { store.notice = nil }
                    }
                    .padding(12)
                    .background(.quaternary)
                }
                if let overview = store.overview {
                    SummaryHeader(overview: overview)
                    Divider()
                    switch store.screen ?? .holdings {
                    case .holdings: HoldingsScreen(overview: overview)
                    case .allocation: AllocationScreen(overview: overview)
                    case .changes: ChangesScreen(overview: overview)
                    }
                } else {
                    VStack(spacing: 12) {
                        Text(store.errorMessage ?? "No data loaded.")
                            .multilineTextAlignment(.center)
                        Text(store.dataDirectory).font(.caption).foregroundStyle(.secondary)
                        Button("Choose Data Folder…") { store.chooseDataDirectory() }
                    }
                    .padding(40)
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                }
            }
        }
        .toolbar {
            ToolbarItemGroup {
                if let overview = store.overview {
                    Picker("Snapshot", selection: selectedDate) {
                        ForEach(overview.dates, id: \.self) { Text($0).tag($0) }
                    }
                }
                Button {
                    store.sync()
                } label: {
                    Label("Sync", systemImage: "arrow.triangle.2.circlepath")
                }
                .disabled(store.isSyncing)
                .help("Fetch current positions from your connected brokerages")
                Button {
                    store.showsConnections = true
                } label: {
                    Label("Connections", systemImage: "link")
                }
                .help("Set up or change the SnapTrade connection")
                Button {
                    isImporting = true
                } label: {
                    Label("Import", systemImage: "square.and.arrow.down")
                }
                .help("Import a Schwab or Fidelity positions export")
                if let pdfURL = store.pdfURL {
                    ShareLink(item: pdfURL) {
                        Label("Share PDF", systemImage: "square.and.arrow.up")
                    }
                    .help("Share this snapshot as a PDF")
                }
                Button {
                    store.chooseDataDirectory()
                } label: {
                    Label("Data Folder", systemImage: "folder")
                }
                .help(store.dataDirectory)
            }
        }
        .fileImporter(isPresented: $isImporting, allowedContentTypes: [.commaSeparatedText, .plainText]) { result in
            if case .success(let url) = result {
                store.importFile(url)
            }
        }
        .dropDestination(for: URL.self) { urls, _ in
            for url in urls {
                store.importFile(url)
            }
            return !urls.isEmpty
        }
        .sheet(isPresented: $store.showsConnections) {
            ConnectionsSheet()
        }
        .frame(minWidth: 980, minHeight: 620)
    }
}
