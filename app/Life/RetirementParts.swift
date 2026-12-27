import SwiftUI

struct BenefitPart: View {
    let life: Life
    let edit: DecisionEdit

    private var decision: Decision { edit.decision }

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat) -> some View {
        AmountField(entry: decision.effect(item), unit: unit, width: width) { edit.set(item, $0) }
    }

    var body: some View {
        let isMarried = life.path.contains { $0.partner != nil }
        let cut = Double(decision.value("benefit_cut") ?? 0) / 10_000
        let parts = [decision.effect("add:pay"), isMarried ? decision.effect("partner_benefit") : nil].compactMap { $0 }
        let total = parts.reduce(0) { $0 + $1.value }
        return VStack(alignment: .leading, spacing: 6) {
            if decision.effect("benefit_cut") != nil {
                HStack(spacing: 8) {
                    Text("Benefits are cut by")
                    field("benefit_cut", .percent, width: 74)
                    Text("of what today's rules promise").foregroundStyle(.secondary)
                }
            }
            if cut > 0, cut < 1, parts.allSatisfy({ !$0.isTyped }) {
                Text("Without a cut, that \(Format.dollars(total / 12)) a month would be \(Format.dollars(Int(Double(total) / (1 - cut)) / 12)), both in today's dollars.")
                    .foregroundStyle(.secondary)
            }
        }
    }
}

struct LeavePart: View {
    let life: Life
    let edit: DecisionEdit

    private var decision: Decision { edit.decision }

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat) -> some View {
        AmountField(entry: decision.effect(item), unit: unit, width: width) { edit.set(item, $0) }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(spacing: 8) {
                InfoLabel(
                    title: "Leave behind",
                    detail: "What you want left at \(life.lastsTo). The ages at the top are the first that leave at least this much, counting any home you own. It doesn't change the chart.\n\n"
                        + "To give money while you're alive, use Add a decision, then One-time money.")
                field("leave", .dollars, width: 104)
                Text("at \(life.lastsTo), in today's dollars")
                RemoveButton("this") { edit.drop(["leave"]) }
            }
            if decision.isOn { LegacyLine(life: life, wanted: decision.value("leave") ?? 0) }
        }
    }
}

private struct LegacyLine: View {
    let life: Life
    let wanted: Int

    var body: some View {
        let left = life.leftBehind
        let home = life.leftInHome ?? 0
        let isEnough = left.map { $0 >= wanted } ?? false
        let parts = left.map { LifeText.short($0 - home) + (home > 0 ? " plus a home worth \(LifeText.short(home))" : "") + " in today's dollars" } ?? ""
        let text: String
        if let left {
            text = isEnough
                ? "You'd leave \(parts)" + (wanted > 0 ? ". That's \(LifeText.short(left - wanted)) more than you want." : ".")
                : "You'd leave \(parts). That's \(LifeText.short(wanted - left)) too little. The ages at the top show when to retire instead."
        } else {
            let age = life.steps.last?.runsOut
            text = "Your money runs out \(age.map { "at \($0)" } ?? "before \(life.lastsTo)"), so there would be none to leave. The ages at the top show when to retire instead."
        }
        return Text(text)
            .font(.callout)
            .foregroundStyle(isEnough ? Color.secondary : Palette.critical)
            .fixedSize(horizontal: false, vertical: true)
    }
}

struct SpendingPart: View {
    let edit: DecisionEdit

    private var decision: Decision { edit.decision }

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat) -> some View {
        AmountField(entry: decision.effect(item), unit: unit, width: width) { edit.set(item, $0) }
    }

    var body: some View {
        HStack(spacing: 8) {
            Text("I'll spend")
            field("spending", .percent, width: 74)
            Text("of what I spend then, on everything else")
            RemoveButton("this") { edit.drop(["spending"]) }
        }
        .help("Applies to every cost except a mortgage, health insurance and any cost listed here. Set any of them yourself below")
    }
}
