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

struct ReviewRow: View {
    let item: ReviewItem
    @EnvironmentObject private var store: Store
    @State private var isNoting = false

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 12) {
            Image(systemName: item.reviewed ? "checkmark.circle.fill" : "circle")
                .foregroundStyle(item.reviewed ? Palette.good : Color.secondary)
                .frame(width: 18)
            Menu(EventName.title(item.event)) {
                ForEach(EventName.all, id: \.self) { event in
                    Button(EventName.title(event)) {
                        store.review(item, event: event, note: item.note)
                    }
                }
            }
            .menuStyle(.borderlessButton)
            .fixedSize()
            .frame(width: 160, alignment: .leading)
            .help("Change what this was. Choosing an entry also marks it reviewed.")
            Text(item.account).frame(width: 150, alignment: .leading).lineLimit(1)
            Text(item.symbol).frame(width: 64, alignment: .leading).fontWeight(.medium)
            VStack(alignment: .leading, spacing: 2) {
                Text(item.summary)
                if !item.priceDetail.isEmpty, !item.summary.hasPrefix(item.priceDetail) {
                    Text("Price \(item.priceDetail)").font(.caption).foregroundStyle(.secondary)
                }
                if !item.note.isEmpty {
                    Text(item.note).font(.caption).foregroundStyle(.secondary)
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            Text(Format.money(item.oldValue)).frame(width: 100, alignment: .trailing)
            Text(Format.money(item.newValue)).frame(width: 100, alignment: .trailing)
            Text(Format.signed(item.impact)).frame(width: 100, alignment: .trailing).fontWeight(.semibold)
            Button(item.reviewed ? "Note…" : "Confirm") {
                if item.reviewed || EventName.wantsNote(item.event) {
                    isNoting = true
                } else {
                    store.review(item, event: item.event, note: item.note)
                }
            }
            .frame(width: 84)
        }
        .monospacedDigit()
        .opacity(item.reviewed ? 0.55 : 1)
        .sheet(isPresented: $isNoting) {
            NoteSheet(item: item)
        }
    }
}

struct ReviewList: View {
    let reconcile: Reconcile
    @EnvironmentObject private var store: Store

    var body: some View {
        let reviewed = reconcile.items.filter(\.reviewed).count
        let openPrices = reconcile.items.filter { !$0.reviewed && $0.event == "price change" }.count
        VStack(alignment: .leading, spacing: 10) {
            HStack(alignment: .firstTextBaseline) {
                Text("\(reviewed) of \(reconcile.totalItems) reviewed. Smallest first, so the biggest changes come last.")
                    .foregroundStyle(.secondary)
                Spacer()
                if openPrices > 0 {
                    Button("Confirm all \(openPrices) price changes") {
                        store.confirmAll(event: "price change")
                    }
                }
            }
            HStack(spacing: 12) {
                Text("").frame(width: 18)
                Text("What it was").frame(width: 160, alignment: .leading)
                Text("Account").frame(width: 150, alignment: .leading)
                Text("Symbol").frame(width: 64, alignment: .leading)
                Text("What happened").frame(maxWidth: .infinity, alignment: .leading)
                Text("Value then").frame(width: 100, alignment: .trailing)
                Text("Value now").frame(width: 100, alignment: .trailing)
                Text("Change").frame(width: 100, alignment: .trailing)
                Text("").frame(width: 84)
            }
            .font(.caption)
            .foregroundStyle(.secondary)
            Divider()
            ForEach(reconcile.items) { item in
                ReviewRow(item: item)
            }
        }
    }
}

struct ChangesScreen: View {
    let overview: Overview
    var scrolls = true
    @State private var showsList = false

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            if let diff = overview.diff, let reconcile = overview.reconcile {
                VStack(alignment: .leading, spacing: 24) {
                    VStack(alignment: .leading, spacing: 4) {
                        Text("What happened between \(diff.from) and \(diff.to)").font(.headline)
                        Text("\(Format.money(diff.oldTotal)) then, \(Format.money(diff.newTotal)) now")
                            .foregroundStyle(.secondary)
                            .monospacedDigit()
                    }
                    HStack(spacing: 16) {
                        StatTile(title: "Bought", value: Format.signed(diff.bought))
                        StatTile(title: "Sold", value: Format.signed(diff.sold))
                        StatTile(title: "Reinvested dividends", value: Format.signed(diff.dividends))
                        StatTile(title: "Price changes", value: Format.signed(diff.price))
                        StatTile(title: "Cash moved", value: Format.signed(diff.cash))
                        if diff.other != 0 {
                            StatTile(title: "Other", value: Format.signed(diff.other))
                        }
                    }

                    HStack {
                        Text("Review each change").font(.headline)
                        Spacer()
                        Picker("View", selection: $showsList) {
                            Text("One at a time").tag(false)
                            Text("List").tag(true)
                        }
                        .pickerStyle(.segmented)
                        .labelsHidden()
                        .fixedSize()
                    }

                    if showsList {
                        ReviewList(reconcile: reconcile)
                    } else {
                        ReviewDeck(items: reconcile.items.filter { !$0.reviewed }, total: reconcile.totalItems)
                    }

                    if !reconcile.unmatched.isEmpty {
                        VStack(alignment: .leading, spacing: 8) {
                            Text("Reviews that match no change").font(.headline)
                            ForEach(reconcile.unmatched) { entry in
                                Text("\(entry.account) · \(entry.symbol) · \(EventName.title(entry.event))")
                            }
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
    }
}

struct NoteSheet: View {
    let item: ReviewItem
    @EnvironmentObject private var store: Store
    @Environment(\.dismiss) private var dismiss
    @State private var note = ""

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            Text("\(item.symbol) in \(item.account)").font(.headline)
            Text("\(item.summary), a change of \(Format.signed(item.impact)).")
                .foregroundStyle(.secondary)
            TextField("What was this? For example: deposit, paid for a purchase", text: $note)
            HStack {
                Spacer()
                Button("Cancel") { dismiss() }
                    .keyboardShortcut(.cancelAction)
                Button("Save") {
                    store.review(item, event: item.event, note: note)
                    dismiss()
                }
                .keyboardShortcut(.defaultAction)
            }
        }
        .padding(20)
        .frame(width: 460)
        .onAppear { note = item.note }
    }
}
