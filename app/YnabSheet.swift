import SwiftUI

struct YnabReview: View {
    let spending: YnabSpending
    let life: Life
    @Binding var choices: [String: String]
    @Binding var usesIncome: Bool

    private var lines: [String] { Ynab.offeredLines(existing) }
    private var existing: [String] { YnabReview.existing(life) }

    static func existing(_ life: Life) -> [String] { life.expenses.map { LifeItem.title($0.item) } }

    private func monthly(_ yearly: Int) -> String { Format.dollars(Int((Double(yearly) / 12).rounded())) }

    private func choice(_ category: YnabCategory) -> String {
        choices[category.id] ?? Ynab.suggestion(for: category, in: spending, lines: lines)
    }

    private var categories: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("1. Check where each YNAB category goes").font(.headline)
            Text("Money moved to savings or investments is not spending, so set those to “Not spending”.")
                .font(.callout).foregroundStyle(.secondary)
            MaybeScroll(enabled: !EditCell.isRendering) {
                Grid(alignment: .leading, horizontalSpacing: 14, verticalSpacing: 6) {
                    ForEach(spending.categories) { category in
                        GridRow {
                            VStack(alignment: .leading, spacing: 0) {
                                Text(category.name).lineLimit(1)
                                Text(category.group).font(.caption).foregroundStyle(.secondary).lineLimit(1)
                            }
                            .frame(width: 170, alignment: .leading)
                            Text(monthly(spending.yearly(category.cents)))
                                .monospacedDigit()
                                .frame(width: 70, alignment: .trailing)
                            if EditCell.isRendering {
                                Text(choice(category)).frame(width: 170, alignment: .leading)
                            } else {
                                Picker(
                                    category.name,
                                    selection: Binding(get: { choice(category) }, set: { choices[category.id] = $0 })
                                ) {
                                    Text("Not spending").tag(Ynab.notSpending)
                                    Text("Its own line").tag(Ynab.ownLine)
                                    Divider()
                                    ForEach(lines, id: \.self) { Text($0).tag("line:" + $0) }
                                }
                                .labelsHidden()
                                .frame(width: 170)
                            }
                        }
                    }
                }
            }
        }
    }

    private func contents(_ line: String) -> String {
        spending.categories
            .filter { Ynab.line(for: $0, in: spending, choices: choices, lines: lines) == line }
            .map { "\($0.name) \(monthly(spending.yearly($0.cents)))" }
            .joined(separator: ", ")
    }

    private var preview: some View {
        let budget = Ynab.budget(spending, choices: choices, existing: existing)
        let now = existing.reduce(0) { $0 + (life.value("expense:\($1)") ?? 0) }
        let new = budget.reduce(0) { $0 + $1.yearly }
        return VStack(alignment: .leading, spacing: 8) {
            Text("2. Your monthly budget").font(.headline)
            Text("Average of \(spending.months.count) full \(spending.months.count == 1 ? "month" : "months"), \(span).")
                .font(.callout).foregroundStyle(.secondary)
            Grid(alignment: .trailing, horizontalSpacing: 18, verticalSpacing: 6) {
                GridRow {
                    Text("").gridColumnAlignment(.leading)
                    Text("Now")
                    Text("From YNAB")
                }
                .font(.caption)
                .foregroundStyle(.secondary)
                ForEach(budget, id: \.line) { entry in
                    let before = life.value("expense:\(entry.line)")
                    GridRow {
                        VStack(alignment: .leading, spacing: 0) {
                            Text(entry.line).lineLimit(1)
                            if entry.line == "Everything else" {
                                Text(contents(entry.line)).font(.caption).foregroundStyle(.secondary)
                                    .fixedSize(horizontal: false, vertical: true)
                            }
                        }
                        .frame(maxWidth: 170, alignment: .leading)
                        .help(contents(entry.line))
                        Text(before.map(monthly) ?? "new").foregroundStyle(.secondary)
                        Text(monthly(entry.yearly)).fontWeight(before == entry.yearly ? .regular : .semibold)
                    }
                }
                Divider()
                GridRow {
                    Text("Total expenses").fontWeight(.semibold)
                    Text(monthly(now)).foregroundStyle(.secondary)
                    Text(monthly(new)).fontWeight(.semibold)
                }
                GridRow {
                    Text("Take-home pay")
                    Text(monthly(life.value("pay") ?? 0)).foregroundStyle(usesIncome ? .secondary : .primary)
                    Text(monthly(spending.yearly(spending.income))).foregroundStyle(usesIncome ? .primary : .secondary)
                }
            }
            .monospacedDigit()
            Toggle("Use YNAB for take-home pay too", isOn: $usesIncome)
                .help("YNAB's figure is everything marked Ready to Assign, which can include refunds, gifts and an account's starting balance")
            Text("Leave this off if your pay changed recently: an average would be out of date.")
                .font(.caption).foregroundStyle(.secondary)
        }
    }

    private var span: String {
        let format = DateFormatter()
        format.locale = Locale(identifier: "en_US_POSIX")
        format.dateFormat = "yyyy-MM-dd"
        let names = [spending.months.first, spending.months.last].compactMap { $0 }.compactMap(format.date)
            .map { $0.formatted(.dateTime.month(.abbreviated).year()) }
        return names.first == names.last ? names.first ?? "" : names.joined(separator: " to ")
    }

    var body: some View {
        HStack(alignment: .top, spacing: 32) {
            categories.frame(width: 470, alignment: .leading)
            MaybeScroll(enabled: !EditCell.isRendering) { preview.frame(width: 340, alignment: .leading) }
                .frame(width: 356)
        }
    }
}

struct YnabSheet: View {
    let life: Life
    @EnvironmentObject private var store: Store
    @Environment(\.dismiss) private var dismiss
    @State private var token = ""
    @State private var isConnected = false
    @State private var isLoading = false
    @State private var status = ""
    @State private var plans: [YnabPlan] = []
    @State private var plan = ""
    @State private var spending: YnabSpending?
    @State private var choices: [String: String] = [:]
    @State private var usesIncome = false

    private func load(_ token: String, isNew: Bool = false) {
        isLoading = true
        status = "Reading from YNAB…"
        Task {
            do {
                let fetch = Ynab.liveFetch(token)
                if plans.isEmpty {
                    plans = try await Ynab.plans(fetch)
                    plan = plans.first?.id ?? ""
                }
                if isNew { Ynab.token = token }
                isConnected = true
                spending = try await Ynab.spending(fetch, plan: plan, today: Store.today())
                Engine.log("ynab: read \(spending?.categories.count ?? 0) categories")
                status = ""
            } catch {
                Engine.log("ynab: could not read the spending")
                status = error.localizedDescription
            }
            isLoading = false
        }
    }

    private var connect: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("1. In YNAB, open Account Settings, then Developer Settings, and create a new personal access token.")
            Text("2. Paste it here.")
            Link("Open YNAB's developer settings", destination: Ynab.tokenPage)
            SecureField("Personal access token", text: $token)
            Text("The token is kept in your Mac's Keychain and sent only to YNAB. The app only reads from YNAB and never changes anything there.")
                .font(.callout).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        }
        .frame(width: 520, alignment: .leading)
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            HStack {
                Text("Fill in your budget from YNAB").font(.title3).fontWeight(.semibold)
                Spacer()
                if plans.count > 1 {
                    Picker("Plan", selection: $plan) { ForEach(plans) { Text($0.name).tag($0.id) } }
                        .fixedSize()
                        .disabled(isLoading)
                        .onChange(of: plan) { old, _ in
                            if !old.isEmpty, let saved = Ynab.token { load(saved) }
                        }
                }
            }
            if let spending {
                YnabReview(spending: spending, life: life, choices: $choices, usesIncome: $usesIncome)
            } else if !isConnected {
                connect
            }
            if !status.isEmpty {
                HStack(spacing: 8) {
                    if isLoading { ProgressView().controlSize(.small) }
                    Text(status).textSelection(.enabled)
                }
            }
            HStack {
                if isConnected {
                    Button("Forget token") {
                        Ynab.token = nil
                        isConnected = false
                        plans = []
                        plan = ""
                        spending = nil
                        status = "Token removed from the Keychain."
                    }
                    .help("Disconnect YNAB from this Mac. Your budget stays as it is")
                }
                Spacer()
                Button("Cancel") { dismiss() }.keyboardShortcut(.cancelAction)
                if let spending {
                    Button("Use these numbers") {
                        Ynab.choices = Ynab.choices.merging(choices) { $1 }
                        let budget = Ynab.budget(spending, choices: choices, existing: YnabReview.existing(life))
                        if store.setBudget(budget, pay: usesIncome ? spending.yearly(spending.income) : nil) { dismiss() }
                    }
                    .keyboardShortcut(.defaultAction)
                    .disabled(isLoading)
                    .help("Replace the expenses in What I do now with the YNAB column")
                } else if !isConnected {
                    Button("Connect") {
                        let entered = token.trimmingCharacters(in: .whitespacesAndNewlines)
                        token = ""
                        load(entered, isNew: true)
                    }
                    .keyboardShortcut(.defaultAction)
                    .disabled(isLoading || token.isEmpty)
                } else {
                    Button("Try again") { if let saved = Ynab.token { load(saved) } }.disabled(isLoading)
                }
            }
        }
        .padding(20)
        .frame(maxHeight: 640)
        .onAppear {
            choices = Ynab.choices
            if let saved = Ynab.token {
                isConnected = true
                load(saved)
            }
        }
    }
}
