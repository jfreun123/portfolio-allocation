import SwiftUI

struct PartnerPart: View {
    let life: Life
    let edit: DecisionEdit

    private var decision: Decision { edit.decision }

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat) -> some View {
        AmountField(entry: decision.effect(item), unit: unit, width: width) { edit.set(item, $0) }
    }

    var body: some View {
        Grid(alignment: .leading, horizontalSpacing: 12, verticalSpacing: 7) {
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
                    Text("once, straight into savings").foregroundStyle(.secondary)
                }
            }
        }
    }
}
