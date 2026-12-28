import SwiftUI
import UniformTypeIdentifiers

enum Screen: String, CaseIterable, Identifiable {
    case holdings
    case allocation
    case changes
    case overTime
    case years
    case want
    case actions
    case reasonable
    case couldChange
    case track
    case plans
    case accuracy
    case setup
    case sources

    var id: String { rawValue }

    var help: String {
        switch self {
        case .holdings: return "Everything you own, by label or by account"
        case .allocation: return "How your money is divided up"
        case .changes: return "What changed since an earlier snapshot, and review it"
        case .overTime: return "Value, money put in, returns and gains over time"
        case .years: return "Income, expenses, contributions and net worth, one row a year"
        case .want: return "The life you're planning: jobs, family, a home and when you retire"
        case .actions: return "What spending, saving or earning a little more today does to that plan"
        case .reasonable: return "Whether your goal holds up, and what would break it"
        case .couldChange: return "Which bets move your plan most, one at a time or together"
        case .track: return "What you really saved and earned, next to what your plan expects"
        case .plans: return "Save versions of your plan and see them side by side"
        case .accuracy: return "The checks run on your numbers, and comparing them with a broker file"
        case .setup: return "Change labels and tax treatment, and manage backups"
        case .sources: return "Where each number comes from and what it cannot tell you"
        }
    }

    var title: String {
        switch self {
        case .holdings: return "Holdings"
        case .allocation: return "Allocation"
        case .changes: return "Changes"
        case .overTime: return "Over time"
        case .years: return "Yearly review"
        case .want: return "What I want"
        case .actions: return "What I can do today"
        case .reasonable: return "Is it reasonable?"
        case .couldChange: return "What could change it"
        case .track: return "Am I on track?"
        case .plans: return "Compare plans"
        case .accuracy: return "Accuracy"
        case .setup: return "Labels & accounts"
        case .sources: return "Data sources"
        }
    }

    var icon: String {
        switch self {
        case .holdings: return "list.bullet.rectangle"
        case .allocation: return "chart.bar.xaxis"
        case .changes: return "arrow.left.arrow.right"
        case .overTime: return "chart.xyaxis.line"
        case .years: return "calendar"
        case .want: return "star"
        case .actions: return "hand.tap"
        case .reasonable: return "scalemass"
        case .couldChange: return "dice"
        case .track: return "flag.checkered"
        case .plans: return "square.split.2x1"
        case .accuracy: return "checkmark.shield"
        case .setup: return "slider.horizontal.3"
        case .sources: return "point.3.connected.trianglepath.dotted"
        }
    }
}

struct ScreenGroup: Identifiable {
    let title: String
    let screens: [Screen]
    var id: String { title }

    static let all = [
        ScreenGroup(title: "How am I investing?", screens: [.holdings, .allocation, .overTime, .changes, .years]),
        ScreenGroup(title: "Where am I going?", screens: [.want, .track, .actions, .reasonable, .couldChange, .plans]),
        ScreenGroup(title: "Behind the numbers", screens: [.accuracy, .setup, .sources]),
    ]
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

    @ViewBuilder private var notice: some View {
        if let text = store.notice {
            HStack(alignment: .top) {
                Text(text).textSelection(.enabled)
                Spacer()
                Button("Dismiss") { store.notice = nil }
            }
            .padding(12)
            .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 10))
            .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(Color.secondary.opacity(0.35)))
            .shadow(radius: 6)
            .padding(16)
        }
    }

    var body: some View {
        NavigationSplitView {
            List(selection: $store.screen) {
                ForEach(ScreenGroup.all) { group in
                    Section(group.title) {
                        ForEach(group.screens) { item in
                            Label(item.title, systemImage: item.icon).tag(item).help(item.help)
                        }
                    }
                }
            }
            .navigationSplitViewColumnWidth(200)
        } detail: {
            VStack(spacing: 0) {
                if let overview = store.overview {
                    SummaryHeader(overview: overview)
                    Divider()
                    switch store.screen ?? .holdings {
                    case .holdings: HoldingsScreen(overview: overview)
                    case .allocation: AllocationScreen(overview: overview)
                    case .changes: ChangesScreen(overview: overview)
                    case .overTime:
                        if let history = store.history {
                            OverTimeScreen(history: history, flowHistory: store.flowHistory)
                        } else {
                            Text("No history could be loaded.").foregroundStyle(.secondary).padding(20)
                        }
                    case .years:
                        if let review = store.yearReview { YearsScreen(review: review) } else { Spacer() }
                    case .want:
                        if let life = store.life { LifeScreen(life: life, opens: store.openedDecision) } else { Spacer() }
                    case .actions:
                        if let life = store.life { ActionsScreen(life: life) } else { Spacer() }
                    case .reasonable:
                        if let life = store.life { ReasonableScreen(life: life) } else { Spacer() }
                    case .couldChange:
                        if let life = store.life { CouldChangeScreen(life: life) } else { Spacer() }
                    case .track:
                        if let life = store.life { TrackScreen(life: life, report: store.tracks).onAppear(perform: store.loadTracks) } else { Spacer() }
                    case .plans:
                        if let life = store.life { PlansScreen(life: life, plans: store.plans).onAppear(perform: store.loadPlans) } else { Spacer() }
                    case .accuracy: AccuracyScreen(overview: overview)
                    case .setup: SetupScreen(overview: overview)
                    case .sources: DataSourcesScreen(overview: overview)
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
            .overlay(alignment: .bottom) { notice }
        }
        .toolbar {
            ToolbarItemGroup {
                if let overview = store.overview {
                    Picker("Snapshot", selection: selectedDate) {
                        ForEach(overview.dates, id: \.self) { Text($0).tag($0) }
                    }
                    .help("Snapshot: choose which saved date to look at")
                }
                Button {
                    store.sync()
                } label: {
                    Label("Sync", systemImage: "arrow.triangle.2.circlepath")
                }
                .disabled(store.isSyncing)
                .help("Sync: get current positions from your brokerages and save a new snapshot")
                Button {
                    store.showsConnections = true
                } label: {
                    Label("Connections", systemImage: "link")
                }
                .help("Connections: link brokerages, match their accounts to yours, turn daily sync on or off")
                Button {
                    isImporting = true
                } label: {
                    Label("Import", systemImage: "square.and.arrow.down")
                }
                .help("Import: add a snapshot from a positions file you downloaded from Schwab or Fidelity")
                if let pdfURL = store.pdfURL {
                    ShareLink(item: pdfURL) {
                        Label("Share PDF", systemImage: "square.and.arrow.up")
                    }
                    .help("Share: send this snapshot as a PDF by Mail, Messages or AirDrop")
                }
                Button {
                    store.chooseDataDirectory()
                } label: {
                    Label("Data Folder", systemImage: "folder")
                }
                .help("Data folder: choose where the app keeps its files. Now \(store.dataDirectory)")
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
