import SwiftUI

struct DecisionEditor: View {
    let life: Life
    let edit: DecisionEdit
    @Binding var opened: String
    @Binding var showsBudget: Bool

    private var decision: Decision { edit.decision }
    private var isBenefit: Bool { decision.kind == DecisionKind.benefits }

    private var lines: [LifeValue] {
        decision.effects.filter { effect in
            let isElsewhere = LifeItem.target(effect.item) == effect.item || effect.item.hasPrefix("set:expense:") || isBenefit && effect.item == "add:pay"
            let isNoSaving = effect.item == "set:retirement" && effect.value == 0 && !effect.isTyped
            return !isElsewhere && !isNoSaving
        }
    }

    @ViewBuilder private var parts: some View {
        if decision.value("asset_price") != nil { HomePart(life: life, edit: edit) }
        if decision.value("market_drop") != nil { CrashPart(life: life, edit: edit) }
        if decision.value("one_off") != nil { OneOffPart(edit: edit) }
        if decision.partnerPay != nil { PartnerPart(life: life, edit: edit) }
        if isBenefit { BenefitPart(life: life, edit: edit) }
        if decision.effects.contains(where: { LifeItem.kids.contains($0.item) }) { KidsPart(life: life, edit: edit) }
        if !lines.isEmpty || decision.pay != nil { ChangeGrid(life: life, edit: edit, lines: lines) }
        if decision.value("spending") != nil { SpendingPart(edit: edit) }
        if let health = decision.effect("health_until_65"), health.isTyped || life.start(decision) < 65 { HealthPart(edit: edit) }
        if decision.value("leave") != nil { LeavePart(life: life, edit: edit) }
    }

    @ViewBuilder private var budget: some View {
        if let budget = Budget.from(decision, in: life) {
            let stage = budget.stage
            VStack(alignment: .leading, spacing: 10) {
                DisclosureTitle(isShown: $showsBudget) {
                    Text("Budget at \(life.start(decision)), in today's dollars").fontWeight(.semibold)
                    if decision.isOn {
                        Text("Spend \(LifeText.perMonth(stage.spent)) a month,").foregroundStyle(.secondary)
                        Text(stage.saved < 0 ? "take \(LifeText.perYear(-stage.saved)) a year from savings" : "save \(LifeText.perYear(stage.saved)) a year")
                            .foregroundStyle(stage.saved < 0 ? Palette.critical : Palette.good)
                    }
                }
                .help("Every cost from this age on. Change any of them here; the rest carry on from before")
                if showsBudget {
                    BudgetTable(
                        budget: budget, creep: life.value("creep") ?? 0, showsTotals: decision.isOn, save: edit.store.saveCost, open: { opened = $0 })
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
            if !decision.warning.isEmpty { WarningLine(text: decision.warning) }
            parts
            budget
            if decision.effects.isEmpty {
                Text("Nothing changes yet. Add what this decision changes.").foregroundStyle(.secondary)
            }
        }
        .monospacedDigit()
    }
}
