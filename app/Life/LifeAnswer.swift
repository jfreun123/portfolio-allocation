import SwiftUI

struct LifeAnswer: View {
    let life: Life
    let plan: LifeStep?
    let hasCrash: Bool

    private var isShort: Bool { plan?.runsOut != nil }
    private var wanted: Int { life.path.compactMap { $0.value("leave") }.max() ?? 0 }

    private func headline(_ decision: Decision) -> String {
        guard let age = decision.earliest else { return "With this plan, there's no age you can retire" }
        guard let safe = decision.earliestSafe else { return "You can retire at \(age), but not if the market crashes then" }
        return safe == age ? "You can retire at \(age), even if the market crashes then" : "You can retire at \(age), or \(safe) if the market crashes then"
    }

    private var bets: String {
        guard life.retiring?.earliest != nil, let worst = life.worstBet else { return "" }
        let rescued = life.setbacks.filter { $0.planBEarliest != nil }.count
        return "That's if every bet pays off. If one goes wrong, "
            + (worst.earliest.map { "it could be as late as \($0)." } ?? "you might never get to.")
            + " Plan B saves you in \(rescued) of \(life.setbacks.count) cases."
    }

    private var outlook: String {
        let home = plan?.years.last?.assetsToday ?? 0
        let result = plan?.runsOut.map { "you'd run out of money at \($0)" }
            ?? "you'd have about \(LifeText.short(plan?.ending ?? 0)) at \(life.lastAge)"
                + (home > 0 ? ", plus a home worth \(LifeText.short(home))" : "") + ", in today's dollars"
        let when = life.retiring.map { "Retiring at \(life.start($0))" } ?? (life.isChanged ? "With these decisions" : "If nothing changes")
        return when + (hasCrash ? " into a \(life.fall) crash, " : ", ") + result + "."
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(life.retiring.map(headline) ?? outlook)
                .font(.system(size: 28, weight: .semibold))
                .foregroundStyle(life.retiring.map { $0.earliest == nil } ?? isShort ? Palette.critical : .primary)
                .fixedSize(horizontal: false, vertical: true)
                .help(
                    "The first age your money lasts to \(life.lastsTo)" + (wanted > 0 ? " with \(LifeText.short(wanted)) left in today's dollars" : "")
                        + ", keeping the rest of your plan where it is. A crash means losing \(life.fall) the year you stop working")
            HStack(spacing: 14) {
                if life.retiring != nil { Text(outlook).foregroundStyle(isShort ? Palette.critical : .primary) }
                InfoLabel(
                    title: "What that means",
                    detail: "Type what things cost now. The plan raises pay and prices together, by \(LifeText.percent(life.inflation)) a year, and shows every result as what it would buy today.\n\nEvery change is worked out twice, two different ways. You'll see a warning if they ever disagree.")
                    .foregroundStyle(.secondary)
            }
            .lineLimit(1)
            if !bets.isEmpty {
                Text(bets).foregroundStyle(.secondary).help("See “What could go wrong” below your decisions")
            }
            if let age = life.mistake {
                WarningLine(text: "The app works this plan out twice, and the two disagree from \(age). Don't rely on these numbers.")
            }
        }
        .monospacedDigit()
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}
