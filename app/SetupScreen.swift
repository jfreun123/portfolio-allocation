import SwiftUI

struct SetupScreen: View {
    let overview: Overview
    var scrolls = true
    @EnvironmentObject private var store: Store
    @State private var newLabelFor: String?
    @State private var newLabel = ""
    @State private var order: [String]

    init(overview: Overview, scrolls: Bool = true) {
        self.overview = overview
        self.scrolls = scrolls
        _order = State(initialValue: SetupScreen.securities(overview).map(\.symbol))
    }

    private struct Security: Identifiable {
        let symbol: String
        let name: String
        let category: String
        let value: Int
        var id: String { symbol }
    }

    private static let newLabelTag = "\u{1}new"
    private let taxTypes = ["taxable", "roth", "traditional", "unknown"]

    private static func securities(_ overview: Overview) -> [Security] {
        var found: [String: Security] = [:]
        for account in overview.accounts {
            for holding in account.holdings {
                let earlier = found[holding.symbol]
                found[holding.symbol] = Security(
                    symbol: holding.symbol, name: holding.name, category: holding.category,
                    value: (earlier?.value ?? 0) + holding.value)
            }
        }
        return found.values.sorted {
            let firstOpen = $0.category == "Uncategorized"
            let secondOpen = $1.category == "Uncategorized"
            return firstOpen != secondOpen ? firstOpen : ($0.value, $1.symbol) > ($1.value, $0.symbol)
        }
    }

    private var listed: [Security] {
        let known = Dictionary(uniqueKeysWithValues: SetupScreen.securities(overview).map { ($0.symbol, $0) })
        return order.compactMap { known[$0] } + SetupScreen.securities(overview).filter { !order.contains($0.symbol) }
    }

    private var labels: [String] {
        overview.byCategory.map(\.label)
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 32) {
                VStack(alignment: .leading, spacing: 12) {
                    Text("Labels").font(.title2).fontWeight(.semibold)
                    Text("A change applies to every snapshot, so the history and charts follow it.")
                        .foregroundStyle(.secondary)
                    TwoColumns(items: listed, minWidth: 560, rowSpacing: 12) { security in
                        HStack(spacing: 12) {
                            Text(security.symbol).frame(width: 76, alignment: .leading).fontWeight(.semibold)
                            Text(security.name).frame(maxWidth: .infinity, alignment: .leading).lineLimit(1)
                                .foregroundStyle(.secondary)
                            Text(Format.money(security.value)).frame(width: 100, alignment: .trailing)
                                .monospacedDigit()
                            Picker(
                                "Label",
                                selection: Binding(
                                    get: { security.category },
                                    set: { choice in
                                        if choice == SetupScreen.newLabelTag {
                                            newLabel = ""
                                            newLabelFor = security.symbol
                                        } else {
                                            store.setCategory(symbol: security.symbol, category: choice)
                                        }
                                    })
                            ) {
                                ForEach(labels, id: \.self) { Text($0).tag($0) }
                                Divider()
                                Text("New label…").tag(SetupScreen.newLabelTag)
                            }
                            .labelsHidden()
                            .frame(width: 210)
                        }
                        .font(.title3)
                    }
                }

                VStack(alignment: .leading, spacing: 12) {
                    Text("Accounts").font(.title2).fontWeight(.semibold)
                    TwoColumns(items: overview.accounts, minWidth: 560, rowSpacing: 12) { account in
                        HStack(spacing: 12) {
                            Text(account.name).lineLimit(1).frame(width: 180, alignment: .leading).fontWeight(.semibold)
                            Text(account.broker).frame(maxWidth: .infinity, alignment: .leading)
                                .foregroundStyle(.secondary)
                            Text(Format.money(account.value)).frame(width: 100, alignment: .trailing)
                                .monospacedDigit()
                            Picker(
                                "Tax treatment",
                                selection: Binding(
                                    get: { account.taxType },
                                    set: { store.setTaxType(account: account.name, taxType: $0) })
                            ) {
                                ForEach(taxTypes, id: \.self) { Text(Format.taxType($0)).tag($0) }
                            }
                            .labelsHidden()
                            .frame(width: 210)
                        }
                        .font(.title3)
                    }
                }

                VStack(alignment: .leading, spacing: 10) {
                    Text("Backups").font(.title2).fontWeight(.semibold)
                    Text(
                        "Before every sync or import, the data files are copied into a dated folder inside "
                            + "\(store.dataDirectory)/backups. The newest 30 are kept. To restore, copy a backup "
                            + "folder's contents back over the data folder."
                    )
                    .foregroundStyle(.secondary)
                    if store.backupDirectory.isEmpty {
                        Text("Those backups sit on the same disk as the data. A second copy somewhere else protects against losing the disk.")
                            .foregroundStyle(.secondary)
                    } else {
                        Text("A second copy also goes to \(store.backupDirectory) after every sync or import.")
                    }
                    HStack {
                        Button("Back up now") { store.backUpNow() }
                            .help("Copy the data files into a new dated backup folder")
                        Button(store.backupDirectory.isEmpty ? "Also back up to another folder…" : "Change the other folder…") {
                            store.chooseBackupDirectory()
                        }
                        .help("Choose a second place for backups, such as another disk or a cloud folder")
                        if !store.backupDirectory.isEmpty {
                            Button("Stop the second copy") { store.stopExtraBackups() }
                                .help("Stop copying backups there. Copies already made stay")
                        }
                    }
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
        .sheet(
            isPresented: Binding(get: { newLabelFor != nil }, set: { if !$0 { newLabelFor = nil } })
        ) {
            VStack(alignment: .leading, spacing: 16) {
                Text("New label for \(newLabelFor ?? "")").font(.headline)
                TextField("Label name", text: $newLabel)
                HStack {
                    Spacer()
                    Button("Cancel") { newLabelFor = nil }
                        .keyboardShortcut(.cancelAction)
                    Button("Use this label") {
                        let name = newLabel.trimmingCharacters(in: .whitespacesAndNewlines)
                        if let symbol = newLabelFor, !name.isEmpty {
                            store.setCategory(symbol: symbol, category: name)
                        }
                        newLabelFor = nil
                    }
                    .keyboardShortcut(.defaultAction)
                }
            }
            .padding(20)
            .frame(width: 420)
        }
    }
}
