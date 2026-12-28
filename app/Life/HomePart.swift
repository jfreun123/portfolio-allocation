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

    private func afterSale(_ sold: Int) -> String {
        guard sold > life.start(decision) else { return "That's not after you buy it, so it isn't sold" }
        guard decision.isOn, let rent = life.stage(at: sold)?.budget.first(where: { $0.item == "expense:Rent / owning" }) else { return "then rent again" }
        return "then rent for \(LifeText.perMonth(rent.amount)) a month" + (rent.source.isEmpty ? "" : ", from “\(rent.source)”")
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
                    edit.drop(["asset_price", "asset_growth", "asset_down", "asset_rate", "asset_help", "asset_sold"])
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
                        detail: "Money from parents or anyone else toward the home. It pays the down payment first, and anything over that makes the mortgage smaller. It can't be more than the home costs, so anything past that isn't counted.\n\nThis treats it as a gift, not a loan, so you don't pay it back.")
                    field("asset_help", .dollars, width: 120)
                    Text("toward it")
                    if sums.isPaidByFamily { Text("it only costs \(LifeText.short(Int(sums.price)))").foregroundStyle(.secondary) }
                    RemoveButton("this help") { edit.drop(["asset_help"]) }
                }
            }
            if let sold = decision.value("asset_sold") {
                HStack(spacing: 8) {
                    InfoLabel(
                        title: "Sell it when you're",
                        detail: "What's left goes into your savings that year: the price then, less 8% for agents and transfer taxes, the rest of the mortgage, and tax on the gain.\n\n"
                            + "The first $250,000 of gain isn't taxed, or $500,000 if you're married. That limit doesn't rise with prices. The rest is taxed at about 30%, a rough rate for federal, state and city together.\n\n"
                            + "After that you rent again. The rent comes from whichever decision last set one, so change it there. To buy a smaller place, add another home at the same age.")
                    field("asset_sold", .age, width: 48)
                    Text(afterSale(sold)).foregroundStyle(sold > life.start(decision) ? Color.secondary : Palette.critical)
                    RemoveButton("the sale") { edit.drop(["asset_sold"]) }
                }
            }
            Text(
                "At \(life.start(decision)) the price tag would say \(LifeText.short(Int(sums.priceTag))), which is \(LifeText.short(Int(sums.price))) in today's money.\n" + (hasMortgage
                    ? "\(LifeText.short(Int(sums.upFront))) up front, then about \(Format.dollars(Int(sums.monthly))) a month, both in today's money and already counted."
                    : "\(LifeText.short(Int(sums.upFront))) in today's money comes out of your savings.")
            )
            .foregroundStyle(.secondary)
            .lineLimit(2, reservesSpace: true)
            .minimumScaleFactor(0.8)
        }
        .lineLimit(1)
    }
}
