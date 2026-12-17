import SwiftUI

struct MaybeScroll<Content: View>: View {
    let enabled: Bool
    @ViewBuilder let content: Content

    var body: some View {
        if enabled {
            ScrollView { content }
        } else {
            content
        }
    }
}

struct SummaryHeader: View {
    let overview: Overview

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 16) {
            VStack(alignment: .leading, spacing: 4) {
                Text(Format.money(overview.total))
                    .font(.system(size: 32, weight: .semibold))
                    .monospacedDigit()
                Text("As of \(overview.date) · Snapshot \(overview.version) of \(overview.dates.count)")
                    .foregroundStyle(.secondary)
            }
            Spacer()
            ReconcileBadge(overview: overview)
        }
        .padding(20)
    }
}

struct HoldingRow: View {
    let symbol: String
    let name: String
    let shares: String
    let price: String
    let value: String
    let share: String
    let gain: String
    var isHeading = false

    var body: some View {
        HStack(spacing: 12) {
            Text(symbol).frame(width: 64, alignment: .leading).fontWeight(isHeading ? .regular : .medium)
            Text(name).frame(maxWidth: .infinity, alignment: .leading).lineLimit(1)
            Text(shares).frame(width: 92, alignment: .trailing)
            Text(price).frame(width: 84, alignment: .trailing)
            Text(value).frame(width: 104, alignment: .trailing)
            Text(share).frame(width: 52, alignment: .trailing)
            Text(gain).frame(width: 100, alignment: .trailing)
        }
        .monospacedDigit()
        .font(isHeading ? .caption : .body)
        .foregroundStyle(isHeading ? .secondary : .primary)
    }
}

struct HoldingsScreen: View {
    let overview: Overview
    var scrolls = true

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 24) {
                ForEach(overview.accounts) { account in
                    VStack(alignment: .leading, spacing: 8) {
                        HStack(alignment: .firstTextBaseline) {
                            Text(account.name).font(.title3).fontWeight(.semibold)
                            Text("\(account.broker) · \(Format.taxType(account.taxType))")
                                .foregroundStyle(.secondary)
                            Spacer()
                            Text(Format.money(account.value)).font(.title3).monospacedDigit()
                            Text(Format.percent(account.value, of: overview.total))
                                .foregroundStyle(.secondary)
                                .monospacedDigit()
                        }
                        HoldingRow(
                            symbol: "Symbol", name: "Category", shares: "Shares", price: "Price", value: "Value",
                            share: "Share", gain: "Gain", isHeading: true)
                        Divider()
                        ForEach(account.holdings) { holding in
                            HoldingRow(
                                symbol: holding.symbol, name: holding.category, shares: holding.shares,
                                price: holding.price, value: Format.money(holding.value),
                                share: Format.percent(holding.value, of: overview.total),
                                gain: holding.gain.map(Format.signed) ?? ""
                            )
                            .help(holding.note.isEmpty ? holding.name : "\(holding.name)\n\(holding.note)")
                        }
                    }
                }
            }
            .padding(20)
        }
    }
}

struct SliceTable: View {
    let title: String
    let slices: [Slice]
    let total: Int
    var label: (String) -> String = { $0 }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title).font(.headline)
            ForEach(slices) { slice in
                HStack {
                    Text(label(slice.label))
                    Spacer()
                    Text(Format.money(slice.value)).monospacedDigit()
                    Text(Format.percent(slice.value, of: total))
                        .foregroundStyle(.secondary)
                        .monospacedDigit()
                        .frame(width: 52, alignment: .trailing)
                }
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

struct AllocationScreen: View {
    let overview: Overview
    var scrolls = true
    @Environment(\.colorScheme) private var colorScheme

    private var ranked: [Slice] {
        overview.byCategory.sorted { $0.value > $1.value }
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 28) {
                VStack(alignment: .leading, spacing: 8) {
                    Text("Allocation by category").font(.headline)
                    let largest = max(ranked.first?.value ?? 1, 1)
                    ForEach(ranked) { slice in
                        HStack(spacing: 12) {
                            Text(slice.label).frame(width: 250, alignment: .leading).lineLimit(1)
                            GeometryReader { geometry in
                                RoundedRectangle(cornerRadius: 4)
                                    .fill(Palette.series(colorScheme))
                                    .frame(
                                        width: max(geometry.size.width * CGFloat(slice.value) / CGFloat(largest), 2))
                            }
                            .frame(height: 14)
                            Text(Format.percent(slice.value, of: overview.total))
                                .frame(width: 52, alignment: .trailing)
                            Text(Format.money(slice.value)).frame(width: 104, alignment: .trailing)
                        }
                        .monospacedDigit()
                        .help("\(slice.label): \(Format.money(slice.value))")
                    }
                }
                HStack(alignment: .top, spacing: 40) {
                    VStack(alignment: .leading, spacing: 20) {
                        SliceTable(title: "By group", slices: overview.byGroup, total: overview.total)
                        SliceTable(title: "By asset class", slices: overview.byAssetClass, total: overview.total)
                    }
                    SliceTable(title: "By account", slices: overview.byAccount, total: overview.total)
                    SliceTable(
                        title: "By tax treatment", slices: overview.byTaxType, total: overview.total,
                        label: Format.taxType)
                }
            }
            .padding(20)
        }
    }
}

struct StatTile: View {
    let title: String
    let value: String

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title).font(.caption).foregroundStyle(.secondary)
            Text(value).font(.title3).monospacedDigit()
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

struct ChangeRow: View {
    let account: String
    let symbol: String
    let kind: String
    let detail: String
    let market: String
    let activity: String
    let other: String
    var isHeading = false

    var body: some View {
        HStack(spacing: 12) {
            Text(account).frame(width: 150, alignment: .leading).lineLimit(1)
            Text(symbol).frame(width: 64, alignment: .leading).fontWeight(isHeading ? .regular : .medium)
            Text(kind).frame(width: 104, alignment: .leading)
            Text(detail).frame(maxWidth: .infinity, alignment: .leading).lineLimit(1)
            Text(market).frame(width: 92, alignment: .trailing)
            Text(activity).frame(width: 92, alignment: .trailing)
            Text(other).frame(width: 92, alignment: .trailing)
        }
        .monospacedDigit()
        .font(isHeading ? .caption : .body)
        .foregroundStyle(isHeading ? .secondary : .primary)
    }
}

struct ChangesScreen: View {
    let overview: Overview
    var scrolls = true
    @State private var explaining: ReconcileItem?

    private func amount(_ cents: Int) -> String {
        cents == 0 ? "" : Format.signed(cents)
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            if let diff = overview.diff, let reconcile = overview.reconcile {
                VStack(alignment: .leading, spacing: 24) {
                    Text("Since \(diff.from)").font(.headline)
                    HStack(spacing: 16) {
                        StatTile(title: "Before", value: Format.money(diff.oldTotal))
                        StatTile(title: "Now", value: Format.money(diff.newTotal))
                        StatTile(title: "Market movement", value: Format.signed(diff.market))
                        StatTile(title: "Activity", value: Format.signed(diff.activity))
                        StatTile(title: "Cash and other", value: Format.signed(diff.unattributed))
                    }

                    let open = reconcile.items.filter { $0.remaining != 0 }
                    if !open.isEmpty {
                        VStack(alignment: .leading, spacing: 8) {
                            Text("Needs explaining").font(.headline)
                            ForEach(open) { item in
                                HStack(spacing: 12) {
                                    Text(item.account).frame(width: 150, alignment: .leading).lineLimit(1)
                                    Text(item.symbol).frame(width: 64, alignment: .leading).fontWeight(.medium)
                                    Text(item.kind).frame(maxWidth: .infinity, alignment: .leading)
                                    Text("\(Format.signed(item.remaining)) left of a \(Format.signed(item.needed)) change")
                                        .monospacedDigit()
                                    Button("Explain…") { explaining = item }
                                }
                            }
                        }
                    }
                    if !reconcile.unmatched.isEmpty {
                        VStack(alignment: .leading, spacing: 8) {
                            Text("Explanations that match no change").font(.headline)
                            ForEach(reconcile.unmatched) { entry in
                                Text(
                                    "\(entry.account) · \(entry.symbol) · \(entry.reason) · "
                                        + Format.signed(entry.amount))
                            }
                        }
                    }

                    VStack(alignment: .leading, spacing: 8) {
                        Text("All changes").font(.headline)
                        ChangeRow(
                            account: "Account", symbol: "Symbol", kind: "Change", detail: "Detail",
                            market: "Market", activity: "Activity", other: "Other", isHeading: true)
                        Divider()
                        ForEach(diff.changes) { change in
                            ChangeRow(
                                account: change.account, symbol: change.symbol, kind: change.kind,
                                detail: change.detail, market: amount(change.market),
                                activity: amount(change.activity), other: amount(change.unattributed))
                        }
                    }
                }
                .padding(20)
            } else {
                Text("This is the first snapshot, so there is nothing to compare it with yet.")
                    .foregroundStyle(.secondary)
                    .padding(20)
            }
        }
        .sheet(item: $explaining) { item in
            ExplainSheet(item: item)
        }
    }
}

struct ExplainSheet: View {
    let item: ReconcileItem
    @EnvironmentObject private var store: Store
    @Environment(\.dismiss) private var dismiss
    @State private var reason = "contribution"
    @State private var amount = ""
    @State private var note = ""
    @State private var problem: String?

    private let reasons = [
        "contribution", "withdrawal", "buy", "sell", "dividend", "interest", "fee", "transfer", "market", "other",
    ]

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            Text("Explain \(item.symbol) in \(item.account)").font(.headline)
            Text("\(Format.signed(item.remaining)) is still unexplained.")
                .foregroundStyle(.secondary)
            Form {
                Picker("Reason", selection: $reason) {
                    ForEach(reasons, id: \.self) { Text($0.capitalized).tag($0) }
                }
                TextField("Amount", text: $amount)
                TextField("Note", text: $note)
            }
            if let problem {
                Text(problem).foregroundStyle(Palette.critical)
            }
            HStack {
                Spacer()
                Button("Cancel") { dismiss() }
                    .keyboardShortcut(.cancelAction)
                Button("Save") {
                    problem = store.explain(item, reason: reason, amount: amount, note: note)
                    if problem == nil {
                        dismiss()
                    }
                }
                .keyboardShortcut(.defaultAction)
            }
        }
        .padding(20)
        .frame(width: 420)
        .onAppear {
            amount = String(format: "%.2f", Double(item.remaining) / 100)
        }
    }
}
