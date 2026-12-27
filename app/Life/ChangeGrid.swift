import SwiftUI

struct ChangeGrid: View {
    let life: Life
    let edit: DecisionEdit
    let lines: [LifeValue]

    private var decision: Decision { edit.decision }

    private var headings: some View {
        GridRow {
            Text("In today's dollars").gridColumnAlignment(.leading)
            Text("Before").help("What it is the year before this starts, with everything earlier in your plan")
            Text("")
            Text("A month").padding(.trailing, 6)
            Text("")
            Text("A year").padding(.trailing, 6)
            Text("").gridColumnAlignment(.leading)
        }
        .font(.caption)
        .foregroundStyle(.secondary)
    }

    private func title(_ effect: LifeValue) -> String {
        LifeItem.title(effect.item)
    }

    private func before(_ effect: LifeValue) -> Int {
        effect.before ?? life.value(LifeItem.target(effect.item)) ?? 0
    }

    private func beforeText(_ effect: LifeValue) -> String {
        let value = before(effect)
        if effect.item.hasPrefix("add:"), value == 0 { return "" }
        return LifeItem.isPaidOverYear(effect.item) ? LifeText.perMonth(value) : LifeText.written(value, LifeItem.unit(effect.item))
    }

    @ViewBuilder private func amounts(_ effect: LifeValue) -> some View {
        if LifeItem.isTypedYearly(effect.item) {
            Text(LifeText.perMonth(effect.value)).foregroundStyle(.secondary).padding(.trailing, 6)
            Text("")
            YearlyField(entry: effect) { edit.set(effect.item, $0) }
        } else if LifeItem.isPaidOverYear(effect.item) {
            MonthlyField(entry: effect, width: 88) { edit.set(effect.item, $0) }
            Text("")
            Text(LifeText.perYear(effect.value)).foregroundStyle(.secondary).padding(.trailing, 6)
        } else {
            Text("")
            Text("")
            AmountField(entry: effect, unit: LifeItem.unit(effect.item), width: 88) { edit.set(effect.item, $0) }
        }
    }

    private func line(_ effect: LifeValue) -> some View {
        let isAdded = effect.item.hasPrefix("add:")
        let isSame = !isAdded && !BudgetRow.isWorthShowing(effect.value - before(effect)) && LifeItem.unit(effect.item) == .dollars
            || effect.value == before(effect) && !isAdded
        return GridRow {
            Text(title(effect)).lineLimit(1).gridColumnAlignment(.leading)
            Text(isSame ? "" : beforeText(effect)).foregroundStyle(.secondary)
            Image(systemName: isAdded ? "plus" : "arrow.right").foregroundStyle(.secondary).opacity(isSame ? 0 : 1)
                .help(isAdded ? "Added on top of whatever it is at that point" : "Replaces what it was")
            amounts(effect)
            HStack(spacing: 12) {
                if LifeItem.unit(effect.item) == .percent { Text("inflation included").foregroundStyle(.secondary) }
                RemoveButton(LifeItem.title(effect.item)) { edit.drop([effect.item]) }
            }
        }
    }

    var body: some View {
        Grid(alignment: .trailing, horizontalSpacing: 12, verticalSpacing: 7) {
            if lines.contains(where: { LifeItem.unit($0.item) == .dollars }) { headings }
            ForEach(lines) { line($0) }
        }
    }
}
