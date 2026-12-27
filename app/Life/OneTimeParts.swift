import SwiftUI

struct OneOffPart: View {
    let edit: DecisionEdit
    @State private var isGift = false

    private var decision: Decision { edit.decision }

    var body: some View {
        let amount = decision.value("one_off") ?? 0
        let isWindfall = amount > 0 || (amount == 0 && isGift)
        return HStack(spacing: 8) {
            Picker(
                "Once",
                selection: Binding(
                    get: { isWindfall },
                    set: { windfall in
                        isGift = windfall
                        if amount != 0 { edit.set("one_off", LifeText.written(windfall ? abs(amount) : -abs(amount), .dollars)) }
                    })
            ) {
                Text("I pay").tag(false)
                Text("I get").tag(true)
            }
            .labelsHidden()
            .fixedSize()
            EditCell(
                text: decision.effect("one_off")?.isTyped == true ? LifeText.written(abs(amount), .dollars) : "",
                prompt: LifeText.written(abs(decision.effect("one_off")?.fallback ?? 0), .dollars), width: 120
            ) { entered in
                let plain = entered.filter { !"-$, ".contains($0) }
                edit.set("one_off", plain.isEmpty ? "" : (isWindfall ? "" : "-") + plain)
            }
            Text("once")
            Text("in today's dollars").foregroundStyle(.secondary)
            RemoveButton("the one-time amount") { edit.drop(["one_off"]) }
        }
    }
}

struct CrashPart: View {
    let life: Life
    let edit: DecisionEdit

    private var decision: Decision { edit.decision }

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat) -> some View {
        AmountField(entry: decision.effect(item), unit: unit, width: width) { edit.set(item, $0) }
    }

    var body: some View {
        HStack(spacing: 8) {
            Text("Everything invested falls")
            field("market_drop", .percent, width: 74)
            Text("once, at \(life.start(decision))")
            RemoveButton("the fall") { edit.drop(["market_drop"]) }
        }
    }
}
