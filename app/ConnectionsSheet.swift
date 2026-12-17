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

    private var appAccounts: [String] {
        store.overview?.accounts.map(\.name) ?? []
    }

    private var isReady: Bool {
        !found.isEmpty && found.allSatisfy { !(choices[$0.id] ?? "").isEmpty }
    }

    private func check() {
        let credentials = SnapTradeCredentials(
            clientId: clientId.trimmingCharacters(in: .whitespacesAndNewlines),
            consumerKey: consumerKey.trimmingCharacters(in: .whitespacesAndNewlines))
        guard !credentials.clientId.isEmpty, !credentials.consumerKey.isEmpty else {
            status = "Enter both the client ID and the consumer key."
            return
        }
        isChecking = true
        status = "Checking…"
        Task {
            do {
                let accounts = try await SnapTrade.accounts(SnapTrade.liveFetch(credentials))
                guard credentials.save() else {
                    throw EngineError(message: "Could not save the keys to the Keychain.")
                }
                found = accounts
                var saved = SnapTrade.mapping
                for account in accounts where saved[account.id] == nil {
                    if appAccounts.contains(account.name) {
                        saved[account.id] = account.name
                    }
                }
                choices = saved
                status =
                    accounts.isEmpty
                    ? "The keys work, but no brokerage is connected yet. Connect one in the SnapTrade dashboard."
                    : "Found \(accounts.count) account\(accounts.count == 1 ? "" : "s"). Match each one below."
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
                Text("1. Create a free personal account in the SnapTrade dashboard and connect your brokerages there.")
                Text("2. Create an API key in the dashboard and paste its client ID and consumer key here.")
                Text("3. Match each account SnapTrade reports to one of yours, so nothing is counted twice.")
                Link("Open the SnapTrade dashboard", destination: SnapTrade.dashboard)
            }
            .foregroundStyle(.secondary)

            Form {
                TextField("Client ID", text: $clientId)
                SecureField("Consumer key", text: $consumerKey)
            }
            HStack {
                Button("Save and check") { check() }
                    .disabled(isChecking)
                Button("Forget keys") {
                    SnapTradeCredentials.clear()
                    clientId = ""
                    consumerKey = ""
                    found = []
                    status = "Keys removed from the Keychain."
                }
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
                        }
                        .labelsHidden()
                        .frame(width: 240)
                    }
                }
            }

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
                .disabled(!isReady)
            }
        }
        .padding(20)
        .frame(width: 620)
        .onAppear {
            if let saved = SnapTradeCredentials.load() {
                clientId = saved.clientId
                consumerKey = saved.consumerKey
            }
            choices = SnapTrade.mapping
        }
    }
}
