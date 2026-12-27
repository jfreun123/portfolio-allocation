import SwiftUI

struct HomePart: View {
    let life: Life
    let edit: DecisionEdit

    private var decision: Decision { edit.decision }

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat) -> some View {
        AmountField(entry: decision.effect(item), unit: unit, width: width) { edit.set(item, $0) }
    }

    private var priceTrend: String {
        let growth = decision.value("asset_growth") ?? life.inflation
        let rate = LifeText.percent(life.inflation)
        if growth == life.inflation { return "Same as inflation, so it's still worth" }
        return "Everything else goes up \(rate), so it's " + (growth < life.inflation ? "only worth" : "worth")
    }

    var body: some View {
        let hasMortgage = decision.value("asset_down") != nil
        let sums = HomeSums(decision, life: life)
        return VStack(alignment: .leading, spacing: 10) {
            HStack(spacing: 8) {
                Text("Buy a home for")
                field("asset_price", .dollars, width: 120)
                Text("in today's money").foregroundStyle(.secondary)
                RemoveButton("the home") {
                    edit.drop(["asset_price", "asset_growth", "asset_down", "asset_rate", "asset_help"])
                }
            }
            HStack(spacing: 8) {
                Text("Pay")
                Picker(
                    "Pay",
                    selection: Binding(
                        get: { hasMortgage },
                        set: { mortgage in
                            guard mortgage != hasMortgage else { return }
                            if mortgage {
                                edit.set("asset_down", "")
                                edit.set("asset_rate", "")
                            } else {
                                edit.drop(["asset_down", "asset_rate"])
                            }
                        })
                ) {
                    Text("with a mortgage").tag(true)
                    Text("all in cash").tag(false)
                }
                .labelsHidden()
                .fixedSize()
                if hasMortgage {
                    field("asset_down", .percent, width: 74)
                    Text("down, at")
                    field("asset_rate", .percent, width: 70)
                    Text("for 30 years")
                }
            }
            if decision.value("asset_growth") != nil {
                HStack(spacing: 8) {
                    Text("Its price goes up")
                    field("asset_growth", .percent, width: 74)
                    Text("a year")
                    Text(priceTrend + " \(LifeText.short(Int(sums.atEnd))) in today's money at \(life.lastsTo)").foregroundStyle(.secondary)
                }
            }
            if decision.value("asset_help") != nil {
                HStack(spacing: 8) {
                    InfoLabel(
                        title: "Family gives",
                        detail: "Money from parents or anyone else toward the home. It pays the down payment first, and anything over that makes the mortgage smaller. If it's more than the price, the rest goes into your savings.\n\nThis treats it as a gift, not a loan, so you don't pay it back.")
                    field("asset_help", .dollars, width: 120)
                    Text("toward it")
                    if sums.leftOver > 0 { Text("and \(LifeText.short(Int(sums.leftOver))) is left for savings").foregroundStyle(.secondary) }
                    RemoveButton("this help") { edit.drop(["asset_help"]) }
                }
            }
            Text(
                "At \(life.start(decision)) the price tag would say \(LifeText.short(Int(sums.priceTag))), which is \(LifeText.short(Int(sums.price))) in today's money.\n" + (hasMortgage
                    ? "\(LifeText.short(Int(sums.upFront))) up front, then about \(Format.dollars(Int(sums.monthly))) a month, both in today's money and already counted."
                    : "\(LifeText.short(Int(sums.upFront))) in today's money comes out of your savings.")
            )
            .foregroundStyle(.secondary)
        }
    }
}
