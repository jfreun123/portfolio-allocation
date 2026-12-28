import SwiftUI

extension Life {
    func isOn(_ item: String) -> Bool { (value(item) ?? 0) != 0 }

    var planned: BetOutcome { BetOutcome(runsOut: steps.last?.runsOut, earliest: retiring?.earliest) }

    var ticked: [Setback] { setbacks.filter(\.isTicked) }

    var counted: [Setback] { ticked.filter { !$0.isMoot } }

    func ticking(_ choice: Tickable) -> [(item: String, value: String)] {
        let swapped = !isOn(choice.item) && !choice.opposite.isEmpty && isOn(choice.opposite)
        return [(choice.item, isOn(choice.item) ? "" : "1")] + (swapped ? [(choice.opposite, "")] : [])
    }

    func label(item: String) -> String {
        setbacks.first { $0.item == item }.map(label) ?? fixLabels.first { $0.item == item }?.text ?? item
    }

    func whyMoot(_ choice: Tickable) -> String? {
        guard choice.isMoot else { return nil }
        guard !choice.blockedBy.isEmpty else { return "changes nothing" }
        let isAboutHome = ["plan_b_early_home", "plan_b_wait_home", "plan_b_cheaper_home", "plan_b_skip_home"].contains(choice.item)
        if isAboutHome, !choice.blockedBy.hasPrefix("plan_b_") { return "you'd own it by then" }
        let reason = label(item: choice.blockedBy)
        return "not if " + (reason.hasPrefix("AI") ? reason : reason.prefix(1).lowercased() + reason.dropFirst())
    }

    func change(from before: BetOutcome, to after: BetOutcome) -> String {
        guard retiring != nil else {
            return before.runsOut == after.runsOut ? "no difference" : after.runsOut.map { "money runs out at \($0)" } ?? "money lasts"
        }
        if after.earliest == nil, before.earliest != nil, let broke = after.runsOut, let retiring, broke < start(retiring) { return "broke at \(broke)" }
        guard let age = after.earliest else { return before.earliest != nil ? "never retire" : before.runsOut == after.runsOut ? "no difference" : "still never retire" }
        guard let planned = before.earliest else { return "at \(age)" }
        let years = abs(age - planned)
        return years == 0 ? "no difference" : "\(years) \(years == 1 ? "year" : "years") \(age > planned ? "later" : "sooner")"
    }

    func ranked(isGood: Bool) -> [String] {
        let weight = { (outcome: BetOutcome) -> Int in
            let ages = self.retiring != nil ? (outcome.earliest, self.planned.earliest) : (outcome.runsOut, self.planned.runsOut)
            return abs((ages.0 ?? 200) - (ages.1 ?? 200))
        }
        return setbacks.filter { $0.isGood == isGood }.enumerated()
            .sorted { (weight($0.element.alone), -$0.offset) > (weight($1.element.alone), -$1.offset) }
            .map(\.element.bet)
    }

    func isWorse(_ after: BetOutcome, than before: BetOutcome) -> Bool {
        retiring != nil ? (after.earliest ?? .max) > (before.earliest ?? .max) : (after.runsOut ?? .max) < (before.runsOut ?? .max)
    }

    func color(of outcome: BetOutcome, against before: BetOutcome) -> Color {
        if ["no difference", "still never retire"].contains(change(from: before, to: outcome)) { return .secondary }
        return isWorse(outcome, than: before) ? Palette.critical : Palette.good
    }

    var homeAhead: Decision? { path.first { $0.ownsHome && start($0) > firstAge } }

    func retiringThen(_ fix: Fix) -> (text: String, isGood: Bool) {
        if let age = fix.with.runsOut { return ("runs out at \(age)", false) }
        let isEnough = fix.with.earliest.map { $0 <= value("plan_b_retire_age") ?? 0 } ?? false
        return isEnough ? ("money lasts", true) : ("leaves too little", false)
    }

    var rentRises: String {
        ((asTicked.first ?? self).value("creep") ?? 0) != 0 ? "rising with inflation and creep" : "rising with inflation"
    }

    func homePriceAhead(_ home: Decision) -> Int {
        let price = home.value("asset_price") ?? 0
        let costsMore = isOn("wrong_home_cost") ? Double(value("bad_home_cost") ?? 0) / 10_000 : 0
        return Int((Double(price) * (1 + costsMore)).rounded())
    }

    var hasPlanB: Bool { fixes.contains { isOn($0.item) && !$0.isMoot } }
}
