import SwiftUI

extension Life {
    var wantedBehind: Int { path.compactMap { $0.value("leave") }.max() ?? 0 }

    private var shortOfLeaving: Int {
        guard let leftBehind, steps.last?.runsOut == nil else { return 0 }
        return max(wantedBehind - leftBehind, 0)
    }

    var headline: String? {
        guard let retiring else { return nil }
        let leaving = "leave \(LifeText.short(wantedBehind)) behind"
        guard let age = retiring.earliest else { return "With this plan, there's no age you can retire" + (shortOfLeaving > 0 ? " and \(leaving)" : "") }
        let isHeldBack = shortOfLeaving > 0 && age > start(retiring)
        if age >= lastAge { return isHeldBack ? "To \(leaving), you'd work until \(age)" : "With this plan, you'd work until \(age)" }
        return isHeldBack ? "To \(leaving), you can retire at \(age)" : "You can retire at \(age)"
    }

    var outlook: String {
        let plan = steps.last
        let home = plan?.years.last?.assetsToday ?? 0
        let result = plan?.runsOut.map { "you'd run out of money at \($0)" }
            ?? "you'd have about \(LifeText.short(plan?.ending ?? 0)) at \(lastAge)" + (home > 0 ? ", plus a home worth \(LifeText.short(home))" : "")
                + ", in today's money" + (shortOfLeaving > 0 ? ". That's \(LifeText.short(shortOfLeaving)) short of the \(LifeText.short(wantedBehind)) you want to leave" : "")
        let when = retiring.map { "Retiring at \(start($0))" } ?? (isChanged ? "With these decisions" : "If nothing changes")
        return when + ", " + result + "."
    }
}

struct LifeAnswer: View {
    let life: Life
    let plan: LifeStep?

    private var isShort: Bool { plan?.runsOut != nil }

    private var meaning: String {
        let first = life.retiring == nil
            ? ""
            : "The first age you can stop work with money lasting to \(life.lastsTo)"
                + (life.wantedBehind > 0 ? " and \(LifeText.short(life.wantedBehind)) left behind, your home included" : "") + ".\n\n"
        return first
            + "Type what things cost now. The plan raises pay and prices together, by \(LifeText.percent(life.inflation)) a year, and shows every result as what it would buy today.\n\nEvery change is worked out twice, two different ways. You'll see a warning if they ever disagree."
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(life.headline ?? life.outlook)
                .font(.system(size: 28, weight: .semibold))
                .foregroundStyle(life.retiring.map { $0.earliest == nil } ?? isShort ? Palette.critical : .primary)
                .lineLimit(1)
                .minimumScaleFactor(0.5)
                .frame(height: 34, alignment: .leading)
            if let age = life.mistake {
                WarningLine(text: "The app works this plan out twice, and the two disagree from \(age). Don't rely on these numbers.").frame(height: 20)
            } else if let ages = life.usualAges {
                Text("One surprise, good or bad, usually makes that \(ages.lowerBound) to \(ages.upperBound).")
                    .font(.title3)
                    .help("Each thing under “What could change it”, one at a time. 3 out of 4 good ones and 3 out of 4 bad ones stay inside these ages. It's a rule of thumb, not odds, and a few big bets go well past it")
                    .lineLimit(1)
                    .frame(height: 20)
            } else {
                Color.clear.frame(height: 20)
            }
            HStack(spacing: 14) {
                if life.retiring != nil { Text(life.outlook).foregroundStyle(isShort ? Palette.critical : .primary) }
                InfoLabel(
                    title: "What that means",
                    detail: meaning)
                    .foregroundStyle(.secondary)
            }
            .lineLimit(1)
            TodaysMoneyBanner(life: life).padding(.top, 8)
        }
        .monospacedDigit()
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}
