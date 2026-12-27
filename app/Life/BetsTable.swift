import SwiftUI

struct BetMark: View {
    let kind: BetKind

    var body: some View {
        Text("BET")
            .font(.caption2)
            .fontWeight(.bold)
            .foregroundStyle(.primary)
            .padding(.horizontal, 6)
            .padding(.vertical, 2)
            .background(Capsule().fill(kind.color.opacity(0.35)))
            .fixedSize()
            .help("A bet: mostly out of your control. “What could go wrong” shows what happens if it doesn't work out")
    }
}

extension Life {
    private static let clashes = ["job_never": ["job_late", "job_short"], "job_late": ["job_never"], "job_short": ["job_never"],
                                  "marry_never": ["partner"], "partner": ["marry_never"]]

    func isOn(_ item: String) -> Bool { (value(item) ?? 0) != 0 }

    var planned: BetOutcome { BetOutcome(runsOut: steps.last?.runsOut, earliest: retiring?.earliest) }

    var ticked: [Setback] { setbacks.filter(\.isTicked) }

    func ticking(_ setback: Setback) -> [(item: String, value: String)] {
        let undone = setback.isTicked ? [] : Life.clashes[setback.bet] ?? []
        return [("wrong_\(setback.bet)", setback.isTicked ? "" : "1")] + ticked.filter { undone.contains($0.bet) }.map { ("wrong_\($0.bet)", "") }
    }

    func answer(_ outcome: BetOutcome) -> String {
        guard retiring != nil else { return outcome.runsOut.map { "Your money runs out at \($0)" } ?? "Your money lasts to \(lastAge)" }
        return outcome.earliest.map { "You can retire at \($0)" } ?? "You could never retire"
    }

    func change(from before: BetOutcome, to after: BetOutcome) -> String {
        guard retiring != nil else {
            return before.runsOut == after.runsOut ? "no difference" : after.runsOut.map { "money runs out at \($0)" } ?? "money lasts"
        }
        guard let age = after.earliest else { return before.earliest == nil ? "no difference" : "never" }
        guard let planned = before.earliest else { return "at \(age)" }
        let years = abs(age - planned)
        return years == 0 ? "no difference" : "\(years) \(years == 1 ? "year" : "years") \(age > planned ? "later" : "sooner")"
    }

    func isWorse(_ after: BetOutcome, than before: BetOutcome) -> Bool {
        retiring != nil ? (after.earliest ?? .max) > (before.earliest ?? .max) : (after.runsOut ?? .max) < (before.runsOut ?? .max)
    }
}

struct TickRow<Label: View>: View {
    let isTicked: Bool
    let color: Color
    let effect: String
    let effectColor: Color
    let toggle: () -> Void
    @ViewBuilder let label: Label

    var body: some View {
        HStack(spacing: 8) {
            Button(action: toggle) {
                Image(systemName: isTicked ? "checkmark.square.fill" : "square")
                    .font(.title3)
                    .foregroundStyle(isTicked ? color : .secondary)
            }
            .buttonStyle(.plain)
            .accessibilityAddTraits(isTicked ? .isSelected : [])
            HStack(spacing: 6) { label }
            Spacer(minLength: 8)
            Text(effect).foregroundStyle(effectColor)
        }
        .lineLimit(1)
        .frame(height: 32)
        .padding(.horizontal, 8)
        .background(RoundedRectangle(cornerRadius: 6).fill(isTicked ? color.opacity(0.14) : .clear))
        .contentShape(Rectangle())
        .onTapGesture(perform: toggle)
    }
}

struct BetsTable: View {
    let life: Life
    let store: Store

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat = 66) -> some View {
        AmountField(entry: life.entry(item), unit: unit, width: width) { store.setLife("base", "", item, $0) }
    }

    private func job(_ setback: Setback) -> String {
        let pay = life.path.first { $0.name == setback.decision }?.pay?.total
        return pay.map { "The \(LifeText.short($0)) job" } ?? setback.decision
    }

    @ViewBuilder private func title(_ setback: Setback) -> some View {
        switch setback.bet {
        case "job_never":
            Text(job(setback) + " never comes")
        case "job_late":
            Text(job(setback) + " comes")
            field("bad_job_late", .age, width: 40)
            Text("years late")
        case "job_short":
            Text(job(setback) + " ends after")
            field("bad_job_years", .age, width: 40)
            Text("years")
        case "job_lost":
            Text("You lose your job at \(setback.age) and earn half" + (setback.next.isEmpty ? " from then on" : " until your next one"))
        case "marry_never":
            Text("You never get married")
        case "partner":
            Text("Your partner earns only")
            field("bad_partner", .percent)
            Text("of what you expect")
        case "kids_early":
            Text("Kids come")
            field("bad_kids_early", .age, width: 40)
            Text("years early")
        default:
            Text("Investments grow")
            field("bad_growth", .percent)
            Text("a year, not \(LifeText.percent(life.value("growth") ?? 0))")
        }
    }

    private func detail(_ setback: Setback) -> String {
        switch setback.bet {
        case "job_short": "After that, " + (setback.next.isEmpty ? "you earn what you earn now" : "“\(setback.next)” starts early")
        case "marry_never": "Everything else stays, kids and home included, so you'd pay for them alone"
        case "job_never", "job_late": "You keep the job you have until then"
        default: "Tick it to see it together with the others"
        }
    }

    private func heading(_ title: String, _ trailing: String) -> some View {
        HStack {
            Text(title).font(.headline)
            Spacer()
            Text(trailing).font(.callout).foregroundStyle(.secondary)
        }
        .padding(.horizontal, 8)
        .padding(.bottom, 4)
    }

    private func fix(_ item: String, @ViewBuilder _ label: () -> some View) -> some View {
        TickRow(isTicked: life.isOn(item), color: Palette.good, effect: "", effectColor: .secondary) {
            store.setLife("base", "", item, life.isOn(item) ? "" : "1")
        } label: {
            label()
        }
    }

    private var home: Decision? { life.path.first(where: \.ownsHome) }
    private var leaves: Bool { life.path.contains { ($0.value("leave") ?? 0) > 0 } }
    private var hasPlanB: Bool {
        life.isOn("plan_b_spend_less") || (leaves && life.isOn("plan_b_leave_less")) || (home != nil && life.isOn("plan_b_skip_home"))
    }

    private var choices: some View {
        VStack(alignment: .leading, spacing: 2) {
            heading("What goes wrong", life.retiring == nil ? "On its own" : "On its own, you'd retire")
            ForEach(life.setbacks) { setback in
                let isWorse = life.isWorse(setback.alone, than: life.planned)
                TickRow(
                    isTicked: setback.isTicked, color: BetKind(setback).color, effect: life.change(from: life.planned, to: setback.alone),
                    effectColor: isWorse ? Palette.critical : .secondary
                ) {
                    store.setLife("base", "", life.ticking(setback))
                } label: {
                    Image(systemName: BetKind(setback).icon).foregroundStyle(BetKind(setback).color).frame(width: 20)
                    title(setback)
                }
                .help(detail(setback))
            }
            heading("What you'd do about it", "").padding(.top, 14)
            fix("plan_b_spend_less") {
                Text("Spend")
                field("plan_b_spending", .percent)
                Text("less, except on housing and kids")
            }
            if leaves {
                fix("plan_b_leave_less") {
                    Text("Leave only")
                    field("plan_b_leave", .dollars, width: 100)
                    Text("behind")
                }
            }
            if let home {
                fix("plan_b_skip_home") { Text("Skip “\(home.name)” and keep renting") }
                    .help("Only counts if you haven't bought it by then. Renting can cost more than owning")
            }
        }
    }

    @ViewBuilder private func result(_ title: String, _ outcome: BetOutcome, against before: BetOutcome, _ comparison: String) -> some View {
        let change = life.change(from: before, to: outcome)
        let isWorse = life.isWorse(outcome, than: before)
        let isBad = life.retiring != nil ? outcome.earliest == nil : outcome.runsOut != nil
        VStack(alignment: .leading, spacing: 4) {
            Text(title).foregroundStyle(.secondary)
            Text(life.answer(outcome)).font(.largeTitle).fontWeight(.semibold).foregroundStyle(isBad ? Palette.critical : .primary)
            if change.hasSuffix("later") || change.hasSuffix("sooner") {
                Text(change + " " + comparison).fontWeight(.medium).foregroundStyle(isWorse ? Palette.critical : Palette.good)
            } else if change == "no difference" {
                Text("No difference").foregroundStyle(.secondary)
            }
        }
    }

    private var asPlanned: String {
        guard let retiring = life.retiring else { return "" }
        if let age = life.together.runsOut, age <= life.start(retiring) { return "Your money would run out at \(age), before you retire." }
        return "If you still retired at \(life.start(retiring)), "
            + (life.together.runsOut.map { "your money would run out at \($0)." } ?? "your money would last to \(life.lastAge).")
    }

    private var answer: some View {
        let count = life.ticked.count
        return VStack(alignment: .leading, spacing: 10) {
            if count == 0 {
                Text("If everything goes to plan").foregroundStyle(.secondary)
                Text(life.answer(life.planned)).font(.largeTitle).fontWeight(.semibold)
                Text("Tick what goes wrong to see what changes.")
            } else {
                result(count == 1 ? "If this goes wrong" : count == 2 ? "If both go wrong" : "If all \(count) go wrong", life.together, against: life.planned, "than your plan")
                if !asPlanned.isEmpty { Text(asPlanned).foregroundStyle(.secondary) }
                Divider()
                if hasPlanB {
                    result("And you do something about it", life.withPlanB, against: life.together, "than doing nothing")
                } else {
                    Text("Tick what you'd do about it to see how much it helps.").foregroundStyle(.secondary)
                }
            }
            Spacer(minLength: 0)
        }
        .padding(16)
        .frame(maxWidth: 440, maxHeight: .infinity, alignment: .topLeading)
        .background(RoundedRectangle(cornerRadius: 10).fill(Color.secondary.opacity(0.08)))
        .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(Color.secondary.opacity(0.35)))
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                Text("What could go wrong").font(.title2).fontWeight(.semibold)
                Text("Tick as many as you like. Your plan doesn't change.").foregroundStyle(.secondary)
                Spacer()
                Button("Untick all") {
                    store.setLife("base", "", (life.ticked.map { "wrong_\($0.bet)" } + ["plan_b_spend_less", "plan_b_leave_less", "plan_b_skip_home"]).map { ($0, "") })
                }
                .disabled(life.ticked.isEmpty && !hasPlanB)
            }
            HStack(alignment: .top, spacing: 24) {
                choices.frame(width: 580)
                answer
                Spacer(minLength: 0)
            }
            .fixedSize(horizontal: false, vertical: true)
        }
        .monospacedDigit()
        .environment(\.highlightsTyped, true)
    }
}
