import AppKit
import SwiftUI

struct ConnectionsSheet: View {
    @EnvironmentObject private var store: Store
    @Environment(\.dismiss) private var dismiss
    @State private var clientId = ""
    @State private var consumerKey = ""
    @State private var found: [SnapTradeAccount] = []
    @State private var choices: [String: String] = [:]
    @State private var status = ""
    @State private var isChecking = false
    @AppStorage("autoSync") private var syncsAutomatically = true

    private var appAccounts: [String] {
        store.overview?.accounts.map(\.name) ?? []
    }

    private var isReady: Bool {
        !found.isEmpty && found.allSatisfy { !(choices[$0.id] ?? "").isEmpty }
    }

    private func check() {
        var credentials = SnapTradeCredentials(
            clientId: clientId.trimmingCharacters(in: .whitespacesAndNewlines),
            consumerKey: consumerKey.trimmingCharacters(in: .whitespacesAndNewlines))
        if let saved = SnapTradeCredentials.load(), saved.clientId == credentials.clientId {
            credentials.userId = saved.userId
            credentials.userSecret = saved.userSecret
        }
        guard !credentials.clientId.isEmpty, !credentials.consumerKey.isEmpty else {
            status = "Enter both the client ID and the consumer key."
            return
        }
        isChecking = true
        status = "Checking…"
        Task {
            do {
                guard credentials.save() else {
                    throw EngineError(message: "Could not save the keys to the Keychain.")
                }
                credentials = try await SnapTrade.withUser(credentials)
                let accounts = try await SnapTrade.accounts(SnapTrade.liveFetch(credentials))
                found = accounts
                var saved = SnapTrade.mapping
                for account in accounts where saved[account.id] == nil {
                    if let match = SnapTrade.suggestion(for: account, among: appAccounts) {
                        saved[account.id] = match
                    } else if let match = Engine.resolveAccount(dataDirectory: store.dataDirectory, label: account.name) {
                        saved[account.id] = match
                    }
                }
                choices = saved
                status =
                    accounts.isEmpty
                    ? "The keys work, but no brokerage is connected yet. Click Connect a brokerage, then check again."
                    : "Found \(accounts.count) account\(accounts.count == 1 ? "" : "s"). "
                        + "Check the matches below, choose one for any left blank, then sync."
            } catch {
                status = error.localizedDescription
            }
            isChecking = false
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            Text("Sync accounts through SnapTrade").font(.headline)
            VStack(alignment: .leading, spacing: 6) {
                Text("1. Create an API key in the SnapTrade dashboard and paste its client ID and consumer key here.")
                Text("2. Click Connect a brokerage and sign in to each one in your browser.")
                Text("3. Match each account SnapTrade reports to one of yours, so nothing is counted twice.")
                Link("Open the SnapTrade dashboard", destination: SnapTrade.dashboard)
            }
            .foregroundStyle(.secondary)

            Form {
                TextField("Client ID", text: $clientId)
                SecureField("Consumer key", text: $consumerKey)
            }
            HStack {
                Button(found.isEmpty ? "Save and check" : "Check again") { check() }
                    .help("Save the keys in the Keychain and list the accounts SnapTrade can see")
                    .disabled(isChecking)
                Button("Connect a brokerage…") {
                    guard let saved = SnapTradeCredentials.load() else {
                        status = "Save the keys first."
                        return
                    }
                    Task {
                        do {
                            NSWorkspace.shared.open(try await SnapTrade.connectionPortal(saved))
                            status = "Finish linking in your browser, then click Save and check."
                        } catch {
                            status = error.localizedDescription
                        }
                    }
                }
                .help("Open SnapTrade in your browser to link a brokerage")
                Button("Forget keys") {
                    SnapTradeCredentials.clear()
                    clientId = ""
                    consumerKey = ""
                    found = []
                    status = "Keys removed from the Keychain."
                }
                .help("Remove the SnapTrade keys from this Mac. Syncing stops until you enter them again; saved data stays")
                Spacer()
            }
            if !status.isEmpty {
                Text(status).textSelection(.enabled)
            }

            if !found.isEmpty {
                Divider()
                ForEach(found) { account in
                    HStack {
                        Text(account.title).lineLimit(1)
                        Spacer()
                        Picker(
                            "",
                            selection: Binding(
                                get: { choices[account.id] ?? "" },
                                set: { choices[account.id] = $0 })
                        ) {
                            Text("Choose…").tag("")
                            ForEach(appAccounts, id: \.self) { Text($0).tag($0) }
                            Text("Add as a new account").tag(SnapTrade.newAccount)
                            Text("Ignore this account").tag(SnapTrade.ignored)
                        }
                        .labelsHidden()
                        .frame(width: 240)
                    }
                }
            }

            Toggle("Sync automatically once a day when the app is opened or brought to the front", isOn: $syncsAutomatically)

            HStack {
                Spacer()
                Button("Close") { dismiss() }
                    .keyboardShortcut(.cancelAction)
                Button("Save and sync now") {
                    SnapTrade.mapping = choices
                    dismiss()
                    store.sync()
                }
                .keyboardShortcut(.defaultAction)
                .help("Save how accounts are matched, then get current positions")
                .disabled(!isReady)
            }
        }
        .padding(20)
        .frame(width: 620)
        .onAppear {
            choices = SnapTrade.mapping
            if let saved = SnapTradeCredentials.load() {
                clientId = saved.clientId
                consumerKey = saved.consumerKey
                check()
            }
        }
    }
}
