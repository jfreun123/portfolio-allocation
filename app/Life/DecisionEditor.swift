import SwiftUI

struct DecisionEditor: View {
    let life: Life
    let edit: DecisionEdit
    @Binding var opened: String
    @Binding var showsBudget: Bool

    private var decision: Decision { edit.decision }

    private var otherChanges: [LifeValue] {
        let inBudget = ["set:pay", "add:pay", "set:retirement"]
        return decision.effects.filter { effect in
            let isChange = LifeItem.target(effect.item) != effect.item
            return isChange && !effect.item.hasPrefix("set:expense:") && !inBudget.contains(effect.item)
        }
    }

    private func isCost(_ change: LifeValue) -> Bool { LifeItem.isExpense(LifeItem.target(change.item)) }

    @ViewBuilder private func grid(_ lines: [LifeValue]) -> some View {
        if !lines.isEmpty { ChangeGrid(life: life, edit: edit, lines: lines) }
    }

    @ViewBuilder private var savingsParts: some View {
        if decision.value("market_drop") != nil { CrashPart(life: life, edit: edit) }
        grid(otherChanges.filter { !isCost($0) })
        if decision.value("leave") != nil { LeavePart(life: life, edit: edit) }
        if decision.value("one_off") != nil { OneOffPart(edit: edit) }
    }

    private var hasMoneyInParts: Bool { decision.partnerPay != nil || [DecisionKind.benefits, DecisionKind.teacher].contains(decision.kind) }

    private var hasMoneyOutParts: Bool {
        decision.effects.contains { ["asset_price", "spending"].contains($0.item) || LifeItem.kids.contains($0.item) } || otherChanges.contains(where: isCost)
    }

    @ViewBuilder private var moneyInParts: some View {
        if decision.partnerPay != nil { PartnerPart(life: life, edit: edit) }
        if decision.kind == DecisionKind.benefits { BenefitPart(life: life, edit: edit) }
        if decision.kind == DecisionKind.teacher { TeachingPart(life: life, edit: edit) }
    }

    @ViewBuilder private var moneyOutParts: some View {
        if decision.value("asset_price") != nil { HomePart(life: life, edit: edit) }
        if decision.effects.contains(where: { LifeItem.kids.contains($0.item) }) {
            Text("Daycare to college is priced per kid.").foregroundStyle(.secondary)
        }
        if decision.value("spending") != nil { SpendingPart(edit: edit) }
        grid(otherChanges.filter(isCost))
    }

    @ViewBuilder private var budget: some View {
        if let budget = Budget.from(decision, in: life) {
            let stage = budget.stage
            VStack(alignment: .leading, spacing: 10) {
                DisclosureTitle(isShown: $showsBudget) {
                    Text(decision.isWaiting ? "Budget if it starts, in today's money" : "Budget at \(life.start(decision)), in today's money").fontWeight(.semibold)
                    if decision.isOn, !decision.isWaiting {
                        Text("Spend \(LifeText.perMonth(stage.spent)) a month,").foregroundStyle(.secondary)
                        Text(stage.saved < 0 ? "take \(LifeText.perYear(-stage.saved)) a year from savings" : "save \(LifeText.perYear(stage.saved)) a year")
                            .foregroundStyle(stage.saved < 0 ? Palette.critical : Palette.good)
                    }
                }
                .help("Every cost from this age on. Change any of them here; the rest carry on from before")
                if showsBudget {
                    BudgetTable(
                        budget: budget, creep: life.value("creep") ?? 0, showsTotals: decision.isOn && !decision.isWaiting, retirement: budget.retirement(from: decision),
                        moneyIn: hasMoneyInParts ? AnyView(VStack(alignment: .leading, spacing: 8) { moneyInParts }) : nil,
                        moneyOut: hasMoneyOutParts ? AnyView(VStack(alignment: .leading, spacing: 8) { moneyOutParts }) : nil,
                        remove: { row in edit.drop([row.entry?.item ?? row.id]) }, kids: edit, save: edit.store.saveCost, open: { opened = $0 })
                }
            }
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 8) {
                DecisionTiming(life: life, edit: edit)
                Spacer(minLength: 0)
                if !decision.about.isEmpty { InfoLabel(title: "Defaults", detail: decision.about).font(.callout).foregroundStyle(.secondary) }
            }
            if decision.name == life.retiring?.name, decision.savingsGoal == nil, !life.setbacks.isEmpty { SuggestedAge(life: life, edit: edit) }
            if decision.kind == DecisionKind.kids { KidsPart(edit: edit) }
            if !decision.warning.isEmpty { WarningLine(text: decision.warning) }
            savingsParts
            budget
            if decision.effects.isEmpty {
                Text("Nothing changes yet. Add what this decision changes.").foregroundStyle(.secondary)
            }
        }
        .monospacedDigit()
    }
}
