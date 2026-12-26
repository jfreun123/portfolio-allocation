import Charts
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
            VStack(alignment: .trailing, spacing: 6) {
                ReconcileBadge(overview: overview)
                AccuracyBadge(audit: overview.audit)
            }
        }
        .padding(20)
    }
}

struct HoldingRow: View {
    let symbol: String
    let category: String
    let name: String
    let shares: String
    let price: String
    let value: String
    let share: String
    let gain: String
    var gainCents = 0
    var isHeading = false

    var body: some View {
        HStack(spacing: 16) {
            Text(symbol).frame(width: 90, alignment: .leading).fontWeight(isHeading ? .regular : .semibold)
            Text(category).frame(minWidth: 220, maxWidth: .infinity, alignment: .leading).lineLimit(1)
            Text(name).frame(minWidth: 160, maxWidth: .infinity, alignment: .leading).lineLimit(1)
                .foregroundStyle(.secondary)
            Text(shares).frame(width: 130, alignment: .trailing)
            Text(price).frame(width: 120, alignment: .trailing)
            Text(value).frame(width: 150, alignment: .trailing).fontWeight(isHeading ? .regular : .medium)
            Text(share).frame(width: 70, alignment: .trailing)
            Text(gain).frame(width: 140, alignment: .trailing)
                .foregroundStyle(isHeading ? Color.secondary : Palette.tone(gainCents))
        }
        .monospacedDigit()
        .font(isHeading ? .callout : .title3)
        .foregroundStyle(isHeading ? .secondary : .primary)
    }
}

struct HoldingsScreen: View {
    let overview: Overview
    var scrolls = true
    var startsByAccount = false
    @AppStorage("holdingsByAccount") private var savedByAccount = false

    private struct Combined: Identifiable {
        let symbol: String
        let category: String
        let name: String
        var shares: Double
        let price: String
        var value: Int
        var gain: Int?
        var accounts: [String]
        var id: String { symbol }
    }

    private struct CashLine: Identifiable {
        let account: String
        let category: String
        let value: Int
        var id: String { account }
    }

    private var byAccount: Bool {
        scrolls ? savedByAccount : startsByAccount
    }

    private static func number(_ text: String) -> Double {
        Double(text.replacingOccurrences(of: ",", with: "")) ?? 0
    }

    private static let shareFormat: NumberFormatter = {
        let formatter = NumberFormatter()
        formatter.numberStyle = .decimal
        formatter.minimumFractionDigits = 4
        formatter.maximumFractionDigits = 4
        formatter.locale = Locale(identifier: "en_US")
        return formatter
    }()

    private var combined: [Combined] {
        var found: [String: Combined] = [:]
        for account in overview.accounts {
            for holding in account.holdings where holding.symbol != "CASH" {
                if var existing = found[holding.symbol] {
                    existing.shares += HoldingsScreen.number(holding.shares)
                    existing.value += holding.value
                    if let gain = holding.gain {
                        existing.gain = (existing.gain ?? 0) + gain
                    }
                    existing.accounts.append(account.name)
                    found[holding.symbol] = existing
                } else {
                    found[holding.symbol] = Combined(
                        symbol: holding.symbol, category: holding.category, name: holding.name,
                        shares: HoldingsScreen.number(holding.shares), price: holding.price, value: holding.value,
                        gain: holding.gain, accounts: [account.name])
                }
            }
        }
        return found.values.sorted { $0.value > $1.value }
    }

    private var cash: [CashLine] {
        overview.accounts.compactMap { account in
            account.holdings.first { $0.symbol == "CASH" }.map {
                CashLine(account: account.name, category: $0.category, value: $0.value)
            }
        }
    }

    private var heading: some View {
        VStack(spacing: 10) {
            HoldingRow(
                symbol: "Symbol", category: byAccount ? "Label" : "Held in", name: "Name", shares: "Shares",
                price: "Price",
                value: "Value", share: "Share", gain: "Gain", isHeading: true)
            Divider()
        }
    }

    private func sectionTitle(_ title: String, _ detail: String, _ value: Int) -> some View {
        HStack(alignment: .firstTextBaseline) {
            Text(title).font(.title).fontWeight(.semibold)
            Text(detail).font(.title3).foregroundStyle(.secondary)
            Spacer()
            Text(Format.money(value)).font(.title).monospacedDigit()
            Text(Format.percent(value, of: overview.total))
                .font(.title3)
                .foregroundStyle(.secondary)
                .monospacedDigit()
        }
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 32) {
                HStack {
                    Text(byAccount ? "Holdings by account" : "Everything you hold, grouped by label, all accounts combined")
                        .font(.headline)
                    Spacer()
                    Picker("View", selection: $savedByAccount) {
                        Text("By label").tag(false)
                        Text("By account").tag(true)
                    }
                    .pickerStyle(.segmented)
                    .labelsHidden()
                    .fixedSize()
                }
                if byAccount {
                    ForEach(overview.accounts) { account in
                        VStack(alignment: .leading, spacing: 10) {
                            sectionTitle(
                                account.name, "\(account.broker) · \(Format.taxType(account.taxType))", account.value)
                            heading
                            ForEach(account.holdings) { holding in
                                HoldingRow(
                                    symbol: holding.symbol, category: holding.category, name: holding.name,
                                    shares: holding.shares, price: holding.price,
                                    value: Format.money(holding.value),
                                    share: Format.percent(holding.value, of: overview.total),
                                    gain: holding.gain.map(Format.signed) ?? "", gainCents: holding.gain ?? 0
                                )
                                .padding(.vertical, 2)
                                .help(holding.note.isEmpty ? holding.name : "\(holding.name)\n\(holding.note)")
                            }
                        }
                    }
                } else {
                    let securities = combined
                    let cashLines = cash
                    ForEach(overview.byCategory.filter { $0.value != 0 }) { label in
                        let rows = securities.filter { $0.category == label.label }
                        let cashRows = cashLines.filter { $0.category == label.label }
                        VStack(alignment: .leading, spacing: 10) {
                            sectionTitle(
                                label.label,
                                "\(rows.count + cashRows.count) holding\(rows.count + cashRows.count == 1 ? "" : "s")",
                                label.value)
                            heading
                            ForEach(rows) { row in
                                HoldingRow(
                                    symbol: row.symbol, category: row.accounts.joined(separator: ", "),
                                    name: row.name,
                                    shares: HoldingsScreen.shareFormat.string(from: NSNumber(value: row.shares)) ?? "",
                                    price: row.price, value: Format.money(row.value),
                                    share: Format.percent(row.value, of: overview.total),
                                    gain: row.gain.map(Format.signed) ?? "", gainCents: row.gain ?? 0
                                )
                                .padding(.vertical, 2)
                                .help("\(row.name)\nHeld in: \(row.accounts.joined(separator: ", "))")
                            }
                            ForEach(cashRows) { line in
                                HoldingRow(
                                    symbol: "CASH", category: line.account, name: "Cash", shares: "", price: "",
                                    value: Format.money(line.value),
                                    share: Format.percent(line.value, of: overview.total), gain: ""
                                )
                                .padding(.vertical, 2)
                            }
                        }
                    }
                }
            }
            .padding(24)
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

struct AllocationPie: View {
    let slices: [Slice]
    let order: [String]
    let total: Int
    @Environment(\.colorScheme) private var colorScheme
    @State private var angle: Double?
    @State private var legendHover: String?

    private func color(_ label: String) -> Color {
        Palette.categorical(order.firstIndex(of: label) ?? order.count, colorScheme)
    }

    private var hovered: Slice? {
        if let legendHover {
            return slices.first { $0.label == legendHover }
        }
        guard let angle else { return nil }
        var running = 0.0
        for slice in slices {
            running += Double(slice.value) / 100
            if angle <= running {
                return slice
            }
        }
        return nil
    }

    var body: some View {
        let focus = hovered
        HStack(alignment: .center, spacing: 48) {
            Chart(slices) { slice in
                SectorMark(
                    angle: .value("Value", Double(slice.value) / 100),
                    innerRadius: .ratio(0.58),
                    outerRadius: .ratio(focus?.label == slice.label ? 1.0 : 0.95),
                    angularInset: 1.5
                )
                .cornerRadius(4)
                .foregroundStyle(color(slice.label))
                .opacity(focus == nil || focus?.label == slice.label ? 1 : 0.35)
            }
            .chartLegend(.hidden)
            .chartAngleSelection(value: $angle)
            .chartBackground { _ in
                VStack(spacing: 4) {
                    if let focus {
                        Text(focus.label).font(.headline).multilineTextAlignment(.center)
                            .frame(maxWidth: 190)
                        Text(Format.percent(focus.value, of: total)).font(.system(size: 30, weight: .semibold))
                            .monospacedDigit()
                        Text(Format.money(focus.value)).foregroundStyle(.secondary).monospacedDigit()
                    } else {
                        Text(Format.money(total)).font(.title2).fontWeight(.semibold).monospacedDigit()
                        Text("\(slices.count) labels").font(.caption).foregroundStyle(.secondary)
                    }
                }
            }
            .frame(width: 400, height: 400)
            .animation(.easeOut(duration: 0.12), value: focus?.label)

            VStack(alignment: .leading, spacing: 4) {
                ForEach(slices) { slice in
                    HStack(spacing: 12) {
                        RoundedRectangle(cornerRadius: 3)
                            .fill(color(slice.label))
                            .frame(width: 14, height: 14)
                        Text(slice.label).frame(minWidth: 280, alignment: .leading)
                        Text(Format.percent(slice.value, of: total))
                            .fontWeight(.semibold)
                            .frame(width: 64, alignment: .trailing)
                        Text(Format.money(slice.value))
                            .foregroundStyle(.secondary)
                            .frame(width: 120, alignment: .trailing)
                    }
                    .padding(.vertical, 4)
                    .padding(.horizontal, 8)
                    .background(
                        RoundedRectangle(cornerRadius: 6)
                            .fill(Color.primary.opacity(focus?.label == slice.label ? 0.08 : 0))
                    )
                    .contentShape(Rectangle())
                    .onHover { inside in
                        if inside {
                            legendHover = slice.label
                        } else if legendHover == slice.label {
                            legendHover = nil
                        }
                    }
                }
            }
            .font(.title3)
            .monospacedDigit()
            Spacer(minLength: 0)
        }
    }
}

struct AllocationScreen: View {
    let overview: Overview
    var scrolls = true
    var startsAsPie = false
    @AppStorage("allocationAsPie") private var savedAsPie = false
    @Environment(\.colorScheme) private var colorScheme

    private var ranked: [Slice] {
        overview.byCategory.filter { $0.value != 0 }.sorted { $0.value > $1.value }
    }

    private var showsPie: Bool {
        scrolls ? savedAsPie : startsAsPie
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 28) {
                VStack(alignment: .leading, spacing: 14) {
                    HStack {
                        Text("Allocation by label").font(.headline)
                        Spacer()
                        Picker("View", selection: $savedAsPie) {
                            Text("Bars").tag(false)
                            Text("Pie").tag(true)
                        }
                        .pickerStyle(.segmented)
                        .labelsHidden()
                        .fixedSize()
                    }
                    if showsPie {
                        AllocationPie(
                            slices: ranked, order: overview.byCategory.map(\.label), total: overview.total)
                    } else {
                        let largest = max(ranked.first?.value ?? 1, 1)
                        ForEach(ranked) { slice in
                            HStack(spacing: 12) {
                                Text(slice.label).frame(width: 290, alignment: .leading).lineLimit(1)
                                GeometryReader { geometry in
                                    RoundedRectangle(cornerRadius: 4)
                                        .fill(Palette.series(colorScheme))
                                        .frame(
                                            width: max(
                                                geometry.size.width * CGFloat(slice.value) / CGFloat(largest), 2))
                                }
                                .frame(height: 16)
                                Text(Format.percent(slice.value, of: overview.total))
                                    .frame(width: 64, alignment: .trailing)
                                Text(Format.money(slice.value)).frame(width: 124, alignment: .trailing)
                            }
                            .font(.title3)
                            .monospacedDigit()
                            .help("\(slice.label): \(Format.money(slice.value))")
                        }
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
    var readOnly = false
    @EnvironmentObject private var store: Store
    @State private var isNoting = false

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 12) {
            Image(systemName: item.reviewed ? "checkmark.circle.fill" : "circle")
                .foregroundStyle(item.reviewed ? Palette.good : Color.secondary)
                .frame(width: 18)
                .opacity(readOnly ? 0 : 1)
            if readOnly {
                Text(EventName.title(item.event)).frame(width: 160, alignment: .leading)
            } else {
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
            }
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
                .foregroundStyle(Palette.tone(item.impact))
            if !readOnly {
                Button(item.reviewed ? "Note…" : "Confirm") {
                    if item.reviewed || EventName.wantsNote(item.event) {
                        isNoting = true
                    } else {
                        store.review(item, event: item.event, note: item.note)
                    }
                }
                .frame(width: 84)
                .help(item.reviewed ? "Add or change the note on this change" : "Mark this change as reviewed")
            }
        }
        .monospacedDigit()
        .opacity(item.reviewed && !readOnly ? 0.55 : 1)
        .sheet(isPresented: $isNoting) {
            NoteSheet(item: item)
        }
    }
}

struct SortHeader: View {
    let title: String
    let column: String
    @Binding var sortColumn: String
    @Binding var ascending: Bool
    var alignment: Alignment = .leading

    var body: some View {
        Button {
            if sortColumn == column {
                ascending.toggle()
            } else {
                sortColumn = column
                ascending = true
            }
        } label: {
            HStack(spacing: 3) {
                if alignment == .trailing {
                    Spacer(minLength: 0)
                }
                Text(title)
                if sortColumn == column {
                    Image(systemName: ascending ? "chevron.up" : "chevron.down").imageScale(.small)
                }
                if alignment == .leading {
                    Spacer(minLength: 0)
                }
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .foregroundStyle(sortColumn == column ? Color.primary : Color.secondary)
        .help("Sort by \(title.lowercased()); click again to reverse")
    }
}

struct ReviewList: View {
    let reconcile: Reconcile
    @EnvironmentObject private var store: Store
    @State private var sortColumn = "size"
    @State private var ascending = true

    private var sorted: [ReviewItem] {
        let items = reconcile.items
        let ordered: [ReviewItem]
        switch sortColumn {
        case "event": ordered = items.sorted { EventName.title($0.event) < EventName.title($1.event) }
        case "account": ordered = items.sorted { $0.account < $1.account }
        case "symbol": ordered = items.sorted { $0.symbol < $1.symbol }
        case "summary": ordered = items.sorted { $0.summary < $1.summary }
        case "then": ordered = items.sorted { $0.oldValue < $1.oldValue }
        case "now": ordered = items.sorted { $0.newValue < $1.newValue }
        case "change": ordered = items.sorted { $0.impact < $1.impact }
        default: ordered = items
        }
        return ascending ? ordered : ordered.reversed()
    }

    var body: some View {
        let reviewed = reconcile.items.filter(\.reviewed).count
        let openPrices = reconcile.items.filter { !$0.reviewed && $0.event == "price change" }.count
        let readOnly = !reconcile.reviewable
        VStack(alignment: .leading, spacing: 10) {
            HStack(alignment: .firstTextBaseline) {
                Text(
                    (readOnly
                        ? "\(reconcile.totalItems) securities changed. "
                        : "\(reviewed) of \(reconcile.totalItems) reviewed. ")
                        + (sortColumn == "size"
                            ? "Smallest change first, so the biggest come last. Click a column heading to sort by it."
                            : "Sorted by a column heading; click it again to reverse.")
                )
                .foregroundStyle(.secondary)
                if sortColumn != "size" {
                    Button("Back to smallest first") {
                        sortColumn = "size"
                        ascending = true
                    }
                }
                Spacer()
                if openPrices > 0, !readOnly {
                    Button("Confirm all \(openPrices) price changes") {
                        store.confirmAll(event: "price change")
                    }
                    .help("Mark every change that is only a price move as reviewed")
                }
            }
            HStack(spacing: 12) {
                Text("").frame(width: 18)
                SortHeader(title: "What it was", column: "event", sortColumn: $sortColumn, ascending: $ascending)
                    .frame(width: 160)
                SortHeader(title: "Account", column: "account", sortColumn: $sortColumn, ascending: $ascending)
                    .frame(width: 150)
                SortHeader(title: "Symbol", column: "symbol", sortColumn: $sortColumn, ascending: $ascending)
                    .frame(width: 64)
                SortHeader(title: "What happened", column: "summary", sortColumn: $sortColumn, ascending: $ascending)
                    .frame(maxWidth: .infinity)
                SortHeader(
                    title: "Value then", column: "then", sortColumn: $sortColumn, ascending: $ascending,
                    alignment: .trailing
                )
                .frame(width: 100)
                SortHeader(
                    title: "Value now", column: "now", sortColumn: $sortColumn, ascending: $ascending,
                    alignment: .trailing
                )
                .frame(width: 100)
                SortHeader(
                    title: "Change", column: "change", sortColumn: $sortColumn, ascending: $ascending,
                    alignment: .trailing
                )
                .frame(width: 100)
                if !readOnly {
                    Text("").frame(width: 84)
                }
            }
            .font(.caption)
            .foregroundStyle(.secondary)
            Divider()
            ForEach(sorted) { item in
                ReviewRow(item: item, readOnly: readOnly)
            }
        }
    }
}

struct ChangesScreen: View {
    let overview: Overview
    var scrolls = true
    @State private var wantsList = false
    @EnvironmentObject private var store: Store

    private var earlierDates: [String] {
        overview.dates.filter { $0 < overview.date }
    }

    var body: some View {
        let isWide = !(overview.reconcile?.reviewable ?? true)
        let openItems = overview.reconcile?.items.filter { !$0.reviewed } ?? []
        let isReviewing = !isWide && !openItems.isEmpty
        Group {
            if let diff = overview.diff, let reconcile = overview.reconcile {
                VStack(alignment: .leading, spacing: 24) {
                    HStack(alignment: .top) {
                        VStack(alignment: .leading, spacing: 4) {
                            Text("What happened between \(diff.from) and \(diff.to)").font(.headline)
                            HStack(spacing: 10) {
                                Text(Format.money(diff.oldTotal))
                                Image(systemName: "arrow.right").foregroundStyle(.secondary)
                                Text(Format.money(diff.newTotal))
                                Text(Format.signed(diff.newTotal - diff.oldTotal))
                                    .fontWeight(.semibold)
                                    .foregroundStyle(Palette.tone(diff.newTotal - diff.oldTotal))
                            }
                            .font(.title2)
                            .monospacedDigit()
                        }
                        Spacer()
                        HStack(spacing: 8) {
                            Text("Compare from")
                            Picker(
                                "From",
                                selection: Binding(get: { diff.from }, set: { store.compare(from: $0) })
                            ) {
                                ForEach(earlierDates, id: \.self) { Text(Format.snapshotLabel($0)).tag($0) }
                            }
                            .labelsHidden()
                            .frame(width: 220, alignment: .trailing)
                            Text("to \(Format.snapshotLabel(diff.to))").foregroundStyle(.secondary)
                        }
                    }
                    HStack(spacing: 16) {
                        StatTile(title: "Bought", value: Format.signed(diff.bought))
                        StatTile(title: "Sold", value: Format.signed(diff.sold))
                        StatTile(title: "Reinvested dividends", value: Format.signed(diff.dividends))
                        StatTile(title: "Price changes", value: Format.signed(diff.price))
                        StatTile(title: "Cash moved", value: Format.signed(diff.cash))
                        StatTile(title: "Other", value: Format.signed(diff.other))
                    }

                    HStack {
                        Text("What changed").font(.headline)
                        if isWide {
                            Text("To review changes, compare with the snapshot just before this one.")
                                .foregroundStyle(.secondary)
                        } else if !isReviewing {
                            Label("Every change has been reviewed", systemImage: "checkmark.circle.fill")
                                .foregroundStyle(Palette.good)
                        }
                        Spacer()
                        Picker("View", selection: $wantsList) {
                            Text(isReviewing ? "One at a time" : "Allocation").tag(false)
                            Text("List").tag(true)
                        }
                        .pickerStyle(.segmented)
                        .labelsHidden()
                        .frame(width: 220, alignment: .trailing)
                        .help("Switch between the summary view and the full list of changes")
                    }

                    if isReviewing && !wantsList {
                        ReviewDeck(
                            items: openItems, total: reconcile.totalItems,
                            fromDate: diff.from, toDate: diff.to, scrolls: scrolls)
                    } else {
                        MaybeScroll(enabled: scrolls) {
                            VStack(alignment: .leading, spacing: 24) {
                                if wantsList {
                                    ReviewList(reconcile: reconcile)
                                }
                                if !wantsList || isReviewing {
                                    AllocationShiftTable(diff: diff)
                                        .frame(maxWidth: .infinity)
                                }
                                if wantsList, !reconcile.unmatched.isEmpty {
                                    VStack(alignment: .leading, spacing: 8) {
                                        Text("Reviews that match no change").font(.headline)
                                        ForEach(reconcile.unmatched) { entry in
                                            Text("\(entry.account) · \(entry.symbol) · \(EventName.title(entry.event))")
                                        }
                                    }
                                }
                            }
                            .padding(.horizontal, 20)
                            .padding(.top, 12)
                            .padding(.bottom, 24)
                        }
                        .padding(.horizontal, -20)
                        .padding(.top, -12)
                        .frame(maxHeight: .infinity, alignment: .top)
                    }
                }
                .padding([.horizontal, .top], 20)
                .frame(maxHeight: .infinity, alignment: .top)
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
