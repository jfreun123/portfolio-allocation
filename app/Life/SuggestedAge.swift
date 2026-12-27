import SwiftUI

extension Life {
    static let survivesShare = 0.75

    var badBets: [Setback] { setbacks.filter { !$0.isGood } }

    var suggestedAge: Int? {
        guard let earliest = planned.earliest, earliest < lastAge else { return nil }
        let ages = badBets.map { $0.alone.earliest ?? .max }.sorted()
        guard !ages.isEmpty else { return earliest }
        let age = max(ages[Int((Double(ages.count) * Life.survivesShare).rounded(.up)) - 1], earliest)
        return age < lastAge ? age : nil
    }

    var usualAges: ClosedRange<Int>? {
        guard let late = suggestedAge, let earliest = planned.earliest else { return nil }
        let ages = setbacks.filter(\.isGood).map { $0.alone.earliest ?? .max }.sorted(by: >)
        guard !ages.isEmpty else { return nil }
        let early = min(ages[Int((Double(ages.count) * Life.survivesShare).rounded(.up)) - 1], earliest)
        return early < late ? early...late : nil
    }

    var isRetiringOutOfReach: Bool { planned.earliest.map { $0 >= lastAge } ?? true }
}

struct SuggestedAge: View {
    let life: Life
    let edit: DecisionEdit

    private var leaving: String { life.wantedBehind > 0 ? " and leaves \(LifeText.short(life.wantedBehind)) behind" : "" }

    private var method: String {
        "The earliest age: it tries every age in turn and works out your whole plan at each one, with pay, tax, every cost and growth, year by year to \(life.lastsTo). The first age where the money lasts\(leaving) is the earliest.\n\n"
            + "The suggested age: it does that again for each of the \(life.badBets.count) things that could go wrong, one at a time, and takes the first age that still works in 3 out of 4 of them. That margin is a rule of thumb, not odds.\n\n"
            + "It isn't a binary search. That skips ages, which is only safe if a later age is always better, and kids, college and job changes can break that. Trying them all takes a fraction of a second."
    }

    private var instead: String {
        let nothing = edit.decision.earliestLeavingNothing.flatMap { $0 < life.lastAge ? $0 : nil }
        guard life.wantedBehind > 0 else { return "No age works with this plan. Spend less or earn more first." }
        return "No age before \(life.lastAge) leaves \(LifeText.short(life.wantedBehind)) behind." + (nothing.map { " Leaving nothing, you could retire at \($0)." } ?? " Leaving nothing doesn't fix it either.")
    }

    var body: some View {
        HStack(spacing: 8) {
            if life.isRetiringOutOfReach {
                Text(instead).foregroundStyle(Palette.critical)
            } else if let age = life.suggestedAge {
                Text("Suggested: \(age)").fontWeight(.semibold)
                Text("The earliest is \(life.planned.earliest ?? age), if everything goes to plan").foregroundStyle(.secondary)
                Button("Use \(age)") { edit.set("from_age", String(age)) }
                    .disabled(life.start(edit.decision) == age)
                    .help("Sets the age you retire to \(age)")
            } else {
                Text("Earliest: \(life.planned.earliest ?? life.lastAge)").fontWeight(.semibold)
                Text("No age holds up in 3 out of 4 things that could go wrong").foregroundStyle(.secondary)
            }
            InfoLabel(title: "How it's worked out", detail: method).foregroundStyle(.secondary)
        }
        .lineLimit(1)
    }
}
