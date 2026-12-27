import SwiftUI

struct PartnerPart: View {
    let life: Life
    let edit: DecisionEdit

    private var decision: Decision { edit.decision }

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat) -> some View {
        AmountField(entry: decision.effect(item), unit: unit, width: width) { edit.set(item, $0) }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Grid(alignment: .leading, horizontalSpacing: 12, verticalSpacing: 7) {
                GridRow {
                    Text("Partner's total pay")
                    field(decision.isMarriage ? "partner_comp" : "partner_pay", .dollars, width: 100)
                    Text("a year before tax, in today's dollars").foregroundStyle(.secondary)
                }
                if decision.value("partner_until") != nil {
                    GridRow {
                        Text("They stop working when you're")
                        field("partner_until", .age, width: 100)
                        Text("whatever you're doing then").foregroundStyle(.secondary)
                    }
                }
                if decision.isMarriage {
                    GridRow {
                        InfoLabel(
                            title: "They bring",
                            detail: "What they'll have saved and invested by the wedding, less anything they owe. It joins your savings that year and grows with them.\n\nThis treats it all as regular investments. If a lot of it is in a 401(k) or IRA, you'd get a bit less of it, since taking it out is taxed.")
                        field("partner_savings", .dollars, width: 100)
                        Text("once, at \(life.start(decision)), in today's dollars").foregroundStyle(.secondary)
                    }
                }
                if let costs = decision.effect("partner_costs"), costs.value != 0 {
                    GridRow {
                        Text("Adds to our spending")
                        MonthlyField(entry: costs) { edit.set("partner_costs", $0) }
                        Text("a month for life, in today's dollars").foregroundStyle(.secondary)
                        RemoveButton("this") { edit.drop(["partner_costs"]) }
                    }
                }
            }
            if let adds = decision.partner { PartnerSummary(adds: adds, costs: decision.value("partner_costs") ?? 0, until: decision.value("partner_until")) }
        }
    }
}

private struct PartnerSummary: View {
    let adds: Partner
    let costs: Int
    let until: Int?

    var body: some View {
        let detail = "Filing taxes together usually costs less than filing apart, most of all when one of you earns much more. The budget below lists it on its own line."
            + (costs > 0 ? "\n\nTheir \(LifeText.perMonth(costs)) a month of added spending is in the budget too." : "")
            + (adds.saved > 0 ? "\n\nAnother \(LifeText.perYear(adds.saved)) a year goes into their 401(k)." : "")
            + "\n\nYou have two incomes" + (until.map { " until \($0)" } ?? "") + " and one budget. Each income starts and stops on its own."
        let tax = adds.taxSaved == 0 ? "" : adds.taxSaved > 0
            ? ", plus \(LifeText.perYear(adds.taxSaved)) saved by filing together" : ", less \(LifeText.perYear(-adds.taxSaved)) of extra tax from filing together"
        return InfoLabel(title: "Takes home \(LifeText.perYear(adds.takeHome - adds.taxSaved)) a year" + tax + ", in today's dollars", detail: detail)
            .fontWeight(.semibold)
    }
}
