import SwiftUI

@MainActor struct DecisionEdit {
    let store: Store
    let decision: Decision

    func set(_ item: String, _ value: String) { store.setLife("decision", decision.name, item, value) }

    func drop(_ items: [String]) { store.setLife("default", decision.name, items.map { ($0, "") }) }

    func setCost(_ item: String, _ entered: String) {
        guard !entered.isEmpty || decision.effect(item) != nil else { return }
        if entered.isEmpty, !decision.hasUsualCost(item) {
            drop([item])
        } else {
            set(item, LifeText.yearly(fromMonthly: entered))
        }
    }

    func save(_ row: BudgetRow, _ entered: String) {
        if LifeItem.isExpense(row.id) {
            setCost("set:" + row.id, decision.keepsCost(row, entered) ? "" : entered)
        } else if row.id == "comp" {
            store.setLife("decision", decision.name, [("comp", entered), ("set:pay", ""), ("set:retirement", "")])
        } else {
            set(row.entry?.item ?? row.id, row.isTypedYearly ? entered : LifeText.yearly(fromMonthly: entered))
        }
    }

    func move(to entered: String, in life: Life) {
        let from = max(Int(entered) ?? decision.fromAgeFallback ?? 0, life.firstAge)
        let length = decision.forYears != nil ? nil : decision.untilAge.map { max($0 - life.start(decision), 1) }
        set("from_age", entered)
        if let length, store.notice == nil { set("until_age", String(min(from + length, 120))) }
    }
}

extension Store {
    func saveCost(_ row: BudgetRow, _ entered: String) {
        switch row.owner {
        case .base:
            setLife("base", "", row.id, row.isTypedYearly ? entered : LifeText.yearly(fromMonthly: entered))
        case .decision(let name):
            guard let decision = life?.decisions.first(where: { $0.name == name }) else { return }
            DecisionEdit(store: self, decision: decision).save(row, entered)
        case nil:
            break
        }
    }
}

extension LifeValue {
    func typedText(_ text: (Int) -> String) -> String { isTyped ? text(value) : "" }

    func hint(_ usual: String) -> String {
        isTyped ? "Clear this to go back to the default, \(usual)" : "This is the default. Type to change it"
    }
}

struct AmountField: View {
    let entry: LifeValue?
    let unit: LifeUnit
    var prompt: String?
    var width: CGFloat = 104
    let save: (String) -> Void

    var body: some View {
        let usual = prompt ?? LifeText.written(entry?.fallback ?? 0, unit)
        EditCell(
            text: entry?.typedText { LifeText.written($0, unit) } ?? "", prompt: usual, width: width, isWholeNumber: unit == .age, save: save
        )
        .help(entry?.hint(usual) ?? "This is the default. Type to change it")
    }
}

struct MonthlyField: View {
    let entry: LifeValue?
    var width: CGFloat = 100
    let save: (String) -> Void

    var body: some View {
        let usual = LifeText.perMonth(entry?.fallback ?? 0)
        EditCell(text: entry?.typedText(LifeText.perMonth) ?? "", prompt: usual, width: width) { save(LifeText.yearly(fromMonthly: $0)) }
            .help("\(Format.dollars(entry?.value ?? 0)) a year. " + (entry?.hint(usual + " a month") ?? ""))
    }
}

struct YearlyField: View {
    let entry: LifeValue?
    let save: (String) -> Void

    var body: some View {
        let usual = LifeText.roundedYear(entry?.fallback ?? 0)
        EditCell(text: entry?.typedText(LifeText.roundedYear) ?? "", prompt: usual, width: 88, save: save)
            .help(entry?.hint(usual + " a year") ?? "")
    }
}

struct RemoveButton: View {
    let title: String
    let action: () -> Void

    init(_ title: String, action: @escaping () -> Void) {
        self.title = title
        self.action = action
    }

    var body: some View {
        Button(action: action) { Image(systemName: "minus.circle") }
            .buttonStyle(.plain)
            .foregroundStyle(.tertiary)
            .help("Remove \(title)")
    }
}

struct DisclosureTitle<Title: View>: View {
    @Binding var isShown: Bool
    @ViewBuilder let title: Title

    var body: some View {
        Button { isShown.toggle() } label: {
            HStack(spacing: 6) {
                Image(systemName: isShown ? "chevron.down" : "chevron.right").foregroundStyle(.secondary).frame(width: 12)
                title
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
    }
}

struct WarningLine: View {
    let text: String

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 6) {
            Image(systemName: "exclamationmark.triangle.fill").foregroundStyle(Palette.warning)
            Text(text).fixedSize(horizontal: false, vertical: true)
        }
        .font(.callout)
    }
}
