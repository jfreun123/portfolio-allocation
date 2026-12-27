import SwiftUI

struct StartAgeField: View {
    let life: Life
    let edit: DecisionEdit
    var fontSize: CGFloat = 13

    private var waited: some View {
        Text(edit.decision.isWaiting ? "–" : String(life.start(edit.decision)))
            .font(.system(size: fontSize))
            .frame(width: 42, alignment: .trailing)
            .padding(.trailing, 6)
            .help(
                "Starts once you've saved \(LifeText.written(edit.decision.savingsGoal, .dollars)) in today's dollars"
                    + (edit.decision.isWaiting ? ", which this plan never reaches in time" : ". The age moves when your plan does"))
    }

    var body: some View {
        if edit.decision.isOn, edit.decision.savingsGoal != nil { waited } else { typed }
    }

    private var typed: some View {
        EditCell(
            text: edit.decision.isFromAgeTyped ? LifeText.written(edit.decision.fromAge, .age) : "",
            prompt: edit.decision.fromAgeFallback.map(String.init) ?? "now", width: 48, isWholeNumber: true, fontSize: fontSize
        ) { edit.move(to: $0, in: life) }
    }
}

struct DecisionTiming: View {
    private enum Ending: Hashable { case good, years, age, decision(String) }

    let life: Life
    let edit: DecisionEdit

    private var decision: Decision { edit.decision }

    private var ending: Ending {
        if !decision.untilDecision.isEmpty { return .decision(decision.untilDecision) }
        return decision.untilAge == nil ? .good : decision.forYears == nil ? .age : .years
    }

    private var startPicker: some View {
        Picker(
            "Starts",
            selection: Binding(
                get: { decision.savingsGoal != nil },
                set: { bySavings in
                    guard bySavings != (decision.savingsGoal != nil) else { return }
                    if bySavings {
                        let saved = max(life.savings(at: life.start(decision)) / 1_000_000 * 1_000_000, 1_000_000)
                        edit.set("from_savings", LifeText.written(saved, .dollars))
                    } else {
                        edit.drop(["from_savings"])
                    }
                })
        ) {
            Text("at age").tag(false)
            Text("once I've saved").tag(true)
        }
        .labelsHidden()
        .fixedSize()
        .help("At a set age, or as soon as your savings and 401(k) reach an amount in today's dollars, not counting a home. The second one moves by itself when a bet goes wrong")
    }

    private func title(_ other: Decision) -> String {
        other.kind == DecisionKind.retire ? "until I retire" : "until “\(other.name)” starts"
    }

    var body: some View {
        let isOnce = decision.isOnce
        let isMarriage = decision.isMarriage
        return HStack(spacing: 8) {
            if decision.canStartBySavings {
                Text("Starts")
                startPicker
            } else {
                Text(isOnce ? "Happens at" : "Starts at")
            }
            if let goal = decision.savingsGoal {
                AmountField(entry: decision.effect("from_savings"), unit: .dollars, prompt: LifeText.written(goal, .dollars), width: 100) {
                    if !$0.isEmpty { edit.set("from_savings", $0) }
                }
                Text(decision.isWaiting ? "which never happens in time" : decision.isOn ? "at \(life.start(decision))" : "")
                    .foregroundStyle(decision.isWaiting ? Palette.critical : .secondary)
            } else {
                StartAgeField(life: life, edit: edit)
                    .help("The age this happens. The same as the age in the list")
            }
            if decision.isJob, decision.kind != DecisionKind.retire {
                let next = life.decisions.first { $0.name == decision.untilDecision }
                Text(
                    next.map { $0.kind == DecisionKind.retire ? "and lasts until you retire at \(life.start($0))" : "and lasts until “\($0.name)” at \(life.start($0))" }
                        ?? "and lasts until your next job or retiring")
                    .help("You have one job at a time, so this ends when the next one starts")
            } else if !isOnce, decision.value("partner_pay") == nil, !isMarriage || ending != .good {
                Text(isMarriage ? "and the marriage lasts" : "and lasts")
                Picker(
                    "Lasts",
                    selection: Binding(
                        get: { ending },
                        set: { chosen in
                            guard chosen != ending else { return }
                            switch chosen {
                            case .good:
                                edit.set(decision.forYears != nil ? "for_years" : decision.untilAge != nil ? "until_age" : "until_decision", "")
                            case .years: edit.set("for_years", String(max((life.end(decision) ?? life.start(decision) + 5) - life.start(decision), 1)))
                            case .age: edit.set("until_age", String(life.end(decision) ?? life.start(decision) + 5))
                            case .decision(let name): edit.set("until_decision", name)
                            }
                        })
                ) {
                    Text("for good").tag(Ending.good)
                    Text("for some years").tag(Ending.years)
                    Text("until age").tag(Ending.age)
                    Divider()
                    ForEach(life.decisions.filter { $0.name != decision.name }) { other in
                        Text(title(other)).tag(Ending.decision(other.name))
                    }
                }
                .labelsHidden()
                .fixedSize()
                .help(
                    decision.value("asset_price") == nil
                        ? "Whether these changes stay, stop at some age, or stop when another decision starts"
                        : "When the monthly changes stop. The home and its mortgage stay either way")
                if let other = life.decisions.first(where: { $0.name == decision.untilDecision }) {
                    Text(
                        !other.isOn
                            ? "which is off, so for good"
                            : life.start(other) > life.start(decision) ? "at \(life.start(other))" : "at \(life.start(other)), so it never starts"
                    )
                    .foregroundStyle(other.isOn && life.start(other) <= life.start(decision) ? Palette.critical : .secondary)
                }
                if let years = decision.forYears {
                    EditCell(text: String(years), width: 48, isWholeNumber: true) { entered in
                        guard let count = Int(entered) else { return }
                        edit.set("for_years", String(max(count, 1)))
                    }
                    .help("The end moves along when you change the starting age")
                    Text("years, until \(life.start(decision) + years)").foregroundStyle(.secondary)
                } else if let until = decision.untilAge {
                    EditCell(text: String(until), width: 48, isWholeNumber: true) { entered in
                        guard let age = Int(entered) else { return }
                        edit.set("until_age", String(max(age, life.start(decision) + 1)))
                    }
                }
            }
        }
        .frame(height: 24)
    }
}
