import SwiftUI

struct BudgetRow: Identifiable {
    let id: String
    let title: String
    var before: Int?
    var now: Int
    var source = ""
    var note = ""
    var isIncome = false
    var isDrift = false
    var entry: LifeValue?
    var save: ((String) -> Void)?

    var change: Int { isDrift ? 0 : now - (before ?? now) }
    var isChanged: Bool { abs(change) >= 1200 }
}

struct BudgetTable: View {
    let stage: Stage
    let old: Stage?
    let income: [BudgetRow]
    let costs: [BudgetRow]
    let creep: Int
    let showsTotals: Bool
    let open: (String) -> Void

    private func monthly(_ yearly: Int) -> String { Format.dollars(Int((Double(yearly) / 12).rounded())) }

    private func yearly(_ cents: Int) -> String { Format.dollars(cents / 100 * 100) }

    private func section(_ title: String, isFirst: Bool = false) -> some View {
        GridRow {
            Text(title).font(.headline).gridColumnAlignment(.leading)
            Text(isFirst && old != nil ? "Before" : "").gridColumnAlignment(.trailing)
            Text("")
            Text(isFirst ? "A month" : "").padding(.trailing, 6).gridColumnAlignment(.trailing)
            Text(isFirst ? "Change" : "").gridColumnAlignment(.trailing)
            Text(isFirst ? "A year" : "").gridColumnAlignment(.trailing)
            Text("").gridColumnAlignment(.leading)
        }
        .font(.caption)
        .foregroundStyle(.secondary)
        .padding(.top, isFirst ? 0 : 10)
    }

    private func change(_ yearly: Int, isGood: Bool) -> some View {
        Text(abs(yearly) < 1200 ? "" : (yearly > 0 ? "+" : "") + monthly(yearly))
            .foregroundStyle(isGood ? Palette.good : Palette.critical)
    }

    @ViewBuilder private func box(_ row: BudgetRow) -> some View {
        if let save = row.save {
            let isTyped = row.entry?.isTyped == true
            EditCell(text: isTyped ? monthly(row.now) : "", prompt: monthly(isTyped ? row.entry?.fallback ?? row.now : row.now), width: 88, save: save)
                .help(row.source.isEmpty ? "A month. Type to change it, or clear it to undo" : "A month. This changes “\(row.source)”, wherever it applies")
        } else {
            Text(monthly(row.now)).padding(.trailing, 6)
        }
    }

    private func line(_ row: BudgetRow) -> some View {
        GridRow {
            Text(row.title).lineLimit(1)
            Text(row.isChanged ? monthly(row.before ?? 0) : "").foregroundStyle(.secondary)
            Image(systemName: "arrow.right").foregroundStyle(.secondary).opacity(row.isChanged ? 1 : 0)
            box(row)
            change(row.change, isGood: (row.change > 0) == row.isIncome)
            Text(yearly(row.now)).foregroundStyle(.secondary)
            HStack(spacing: 0) {
                Text(row.note)
                if !row.source.isEmpty {
                    Button(row.source) { open(row.source.components(separatedBy: " + ").first ?? "") }
                        .buttonStyle(.plain)
                        .help("Set by this decision. Click to open it")
                }
            }
            .foregroundStyle(.tertiary)
        }
        .foregroundStyle(row.isChanged || old == nil ? .primary : .secondary)
        .frame(minHeight: 22)
    }

    private func total(_ title: String, _ now: Int, _ before: Int?, isGoodUp: Bool = true, isResult: Bool = false) -> some View {
        let moved = now - (before ?? now)
        return GridRow {
            Text(title)
            Text(abs(moved) >= 1200 ? monthly(before ?? 0) : "").foregroundStyle(.secondary)
            Image(systemName: "arrow.right").foregroundStyle(.secondary).opacity(abs(moved) >= 1200 ? 1 : 0)
            Text(monthly(now)).padding(.trailing, 6)
            change(moved, isGood: (moved > 0) == isGoodUp)
            Text(yearly(now))
        }
        .fontWeight(.semibold)
        .foregroundStyle(isResult ? (now < 0 ? Palette.critical : Palette.good) : .primary)
        .frame(minHeight: 22)
    }

    private var drift: Int { costs.filter(\.isDrift).reduce(0) { $0 + $1.now - ($1.before ?? $1.now) } }

    var body: some View {
        Grid(alignment: .trailing, horizontalSpacing: 12, verticalSpacing: 5) {
            section("Money in", isFirst: true)
            ForEach(income) { line($0) }
            if income.count != 1 { total("Total in", stage.received, old?.received) }
            section("Money out")
            ForEach(costs) { line($0) }
            if abs(drift) >= 1200 {
                GridRow {
                    Text(drift > 0 ? "Spending creeps up" : "Inflation shrinks the mortgage")
                    Text("")
                    Text("")
                    Text("")
                    Text((drift > 0 ? "+" : "") + monthly(drift))
                    Text("")
                    Text(drift > 0 ? "\(String(format: "%g", Double(creep) / 100))% a year, already in the costs above" : "already in the costs above")
                }
                .foregroundStyle(.tertiary)
                .frame(minHeight: 22)
            }
            if showsTotals {
                total("Total out", stage.spent, old?.spent, isGoodUp: false)
                section("What's left")
                total("Into investments", stage.left, old?.left)
                total("Into 401(k) plans", stage.contributed, old?.contributed)
                total("Added to savings", stage.saved, old?.saved, isResult: true)
            }
        }
        .monospacedDigit()
        .environment(\.highlightsTyped, true)
    }
}
