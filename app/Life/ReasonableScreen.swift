import SwiftUI

struct Verdict {
    enum Level: String {
        case solid = "Solid"
        case reasonable = "Reasonable"
        case shaky = "Shaky"
        case out = "Out of reach"
    }

    let level: Level
    let survived: [Setback]
    let broken: [Setback]
    var tried: Int { survived.count + broken.count }
}

extension Life {
    func survives(_ outcome: BetOutcome) -> Bool {
        guard let retiring else { return outcome.runsOut == nil }
        return outcome.earliest.map { $0 <= start(retiring) } ?? false
    }

    var verdict: Verdict {
        let bad = ranked(isGood: false).compactMap { bet in setbacks.first { $0.bet == bet } }
        let survived = bad.filter { survives($0.alone) }
        let share = bad.isEmpty ? 1 : Double(survived.count) / Double(bad.count)
        let level: Verdict.Level = !survives(planned) ? .out : share >= 0.85 ? .solid : share >= 0.5 ? .reasonable : .shaky
        return Verdict(level: level, survived: survived, broken: bad.filter { !survives($0.alone) })
    }

    var goal: String { retiring.map { "Retiring at \(start($0))" } ?? "Making your money last to \(lastAge)" }

    func grouped(_ setbacks: [Setback]) -> [(kind: BetKind, bets: [Setback])] {
        BetKind.allCases.map { kind in (kind, setbacks.filter { BetKind($0) == kind }) }.filter { !$0.bets.isEmpty }
    }
}

struct ReasonableScreen: View {
    let life: Life
    var scrolls = true
    var replaying: Int?
    @EnvironmentObject private var store: Store

    private func color(_ level: Verdict.Level) -> Color {
        switch level {
        case .solid: Palette.good
        case .reasonable: .primary
        case .shaky, .out: Palette.critical
        }
    }

    private func explained(_ verdict: Verdict) -> String {
        if verdict.level == .out { return "\(life.goal) doesn't work even if everything goes to plan." }
        guard let worst = life.grouped(verdict.broken).max(by: { $0.bets.count < $1.bets.count }) else {
            return "\(life.goal) still works whichever single thing goes wrong."
        }
        return "\(life.goal) still works in \(verdict.survived.count) of \(verdict.tried) things that could go wrong, one at a time. "
            + "Most of what breaks it is about \(worst.kind.rawValue.lowercased())."
    }

    private var slack: [(title: String, value: String, about: String)] {
        var found: [(String, String, String)] = []
        if let retiring = life.retiring, let earliest = retiring.earliest {
            let spare = life.start(retiring) - earliest
            found.append(("Time to spare", spare == 0 ? "none" : "\(abs(spare)) \(abs(spare) == 1 ? "year" : "years")" + (spare < 0 ? " short" : ""), "You could retire at \(earliest) if everything goes to plan"))
        }
        if let years = life.steps.last?.years, let retiring = life.retiring, let saved = years.first(where: { $0.age == life.start(retiring) }) {
            found.append(("Saved by then", LifeText.short(saved.netWorthToday), "In today's money, home aside. You have \(LifeText.short(life.today)) now"))
        }
        return found
    }

    private func list(_ title: String, _ setbacks: [Setback], isBroken: Bool) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(title).font(.title2).fontWeight(.semibold)
            if setbacks.isEmpty { Text("Nothing, one at a time.").foregroundStyle(.secondary) }
            ForEach(setbacks) { setback in
                HStack(spacing: 8) {
                    Image(systemName: BetKind(setback).icon).foregroundStyle(BetKind(setback).color).frame(width: 20)
                    Text(life.label(setback))
                    Spacer(minLength: 12)
                    Text(life.change(from: life.planned, to: setback.alone)).foregroundStyle(isBroken ? Palette.critical : .secondary)
                }
                .lineLimit(1)
                .frame(height: 24)
            }
        }
        .frame(maxWidth: .infinity, alignment: .topLeading)
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 24) {
                if life.setbacks.isEmpty {
                    Text("Add your date of birth under “What I want” first.").font(.title3)
                } else {
                    let verdict = life.verdict
                    SideBySide {
                        VStack(alignment: .leading, spacing: 6) {
                            Text(verdict.level.rawValue)
                                .font(.system(size: 34, weight: .semibold))
                                .foregroundStyle(color(verdict.level))
                                .help("Solid: it survives at least 85% of what could go wrong, one at a time. Reasonable: at least half. Shaky: less. This is a rule of thumb, not odds")
                            Text(explained(verdict)).font(.title3).fixedSize(horizontal: false, vertical: true)
                            Text("Counting what survives isn't the same as the chance it works: some of these are far likelier than others.").foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                        }
                    } trailing: {
                        HStack(alignment: .top, spacing: 32) {
                            ForEach(slack, id: \.title) { item in
                                VStack(alignment: .leading, spacing: 4) {
                                    Text(item.title).foregroundStyle(.secondary)
                                    Text(item.value).font(.title).fontWeight(.semibold)
                                    Text(item.about).font(.callout).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                                }
                                .frame(maxWidth: .infinity, alignment: .leading)
                            }
                        }
                    }
                    if let replay = life.replay {
                        ReplayPart(life: life, replay: replay, picked: replaying, years: store.replay) { age in
                            if let retiring = life.retiring { store.setLife("decision", retiring.name, "from_age", String(age)) }
                        }
                    }
                    HStack(alignment: .top, spacing: 48) {
                        list("What breaks it", verdict.broken, isBroken: true)
                        list("What it survives", verdict.survived, isBroken: false)
                    }
                    HStack(spacing: 6) {
                        Text("To change the amounts, or see several at once, go to")
                        Button("What could change it") { store.screen = .couldChange }.buttonStyle(.link)
                    }
                    .foregroundStyle(.secondary)
                    BetsBanner(life: life, open: store.show)
                }
            }
            .monospacedDigit()
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
