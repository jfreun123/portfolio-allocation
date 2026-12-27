import SwiftUI

enum BetKind: String, CaseIterable {
    case work = "Work"
    case family = "Family"
    case market = "Markets"

    init(_ setback: Setback) {
        self = setback.bet.hasPrefix("job") ? .work : setback.bet == "growth" ? .market : .family
    }

    var color: Color {
        switch self {
        case .work: Palette.workBet
        case .family: Palette.familyBet
        case .market: Palette.marketBet
        }
    }

    var icon: String {
        switch self {
        case .work: "briefcase.fill"
        case .family: "heart.fill"
        case .market: "chart.line.uptrend.xyaxis"
        }
    }
}

struct Bet: Identifiable {
    let kind: BetKind
    let text: String
    let decision: String
    var id: String { text }
}

extension Life {
    var bets: [Bet] { workBets + familyBets + marketBets }

    private func setback(_ bets: String...) -> Setback? { setbacks.first { bets.contains($0.bet) } }

    private var workBets: [Bet] {
        var found: [Bet] = []
        if setback("job_lost") != nil {
            let next = path.filter(\.isJob).map(start).min()
            found.append(Bet(kind: .work, text: "You keep your \(LifeText.short(pay.total)) job" + (next.map { " until \($0)" } ?? ""), decision: ""))
        }
        if let name = setback("job_never", "job_late", "job_short")?.decision, let job = path.first(where: { $0.name == name }), let total = job.pay?.total {
            found.append(Bet(kind: .work, text: "You land a \(LifeText.short(total)) job at \(start(job))", decision: name))
            found.append(Bet(kind: .work, text: end(job).map { "It lasts until \($0)" } ?? "It lasts for good", decision: name))
        }
        return found
    }

    private var familyBets: [Bet] {
        var found: [Bet] = []
        if let name = setback("marry_never")?.decision, let wedding = path.first(where: { $0.name == name }) {
            found.append(Bet(kind: .family, text: "You get married at \(start(wedding))", decision: name))
        }
        if let name = setback("partner")?.decision, let pay = path.first(where: { $0.name == name })?.partnerPay {
            found.append(Bet(kind: .family, text: "Your partner earns \(LifeText.short(pay)) a year", decision: name))
        }
        if let kids = setback("kids_early") {
            found.append(Bet(kind: .family, text: "Your first kid comes at \(kids.age)", decision: kids.decision))
        }
        return found
    }

    private var marketBets: [Bet] {
        setback("growth") == nil ? [] : [Bet(kind: .market, text: "Investments grow \(LifeText.percent(value("growth") ?? 0)) a year", decision: "")]
    }

    func bet(on decision: Decision) -> BetKind? { bets.first { $0.decision == decision.name }?.kind }
}

struct TodaysMoneyBanner: View {
    let life: Life
    @AppStorage("lifeDollars") private var dollars = Dollars.today

    private var example: String {
        let age = life.retiring.map(life.start) ?? life.lastAge
        let actual = Dollars.actual.of(10_000, life.priceLevel(at: age))
        return "$100 here buys what $100 buys now. At \(age), that would take about \(Format.dollars(actual))."
    }

    var body: some View {
        HStack(spacing: 10) {
            Image(systemName: "dollarsign.circle.fill").font(.title2)
            Text(dollars == .today ? "Everything is in today's money" : "Today's money up here, actual dollars in the tables below").font(.title3).fontWeight(.semibold)
            Text(example).foregroundStyle(Color.primary)
            Spacer(minLength: 0)
        }
        .foregroundStyle(Color.accentColor)
        .lineLimit(1)
        .padding(.horizontal, 14)
        .padding(.vertical, 10)
        .background(RoundedRectangle(cornerRadius: 10).fill(Color.accentColor.opacity(0.12)))
        .help("Prices go up \(LifeText.percent(life.inflation)) a year in this plan. That is already taken out, so you can compare every amount with now")
    }
}

struct BetsBanner: View {
    let life: Life
    @Binding var opened: String

    private var risk: String {
        guard life.retiring?.earliest != nil, let worst = life.worstBet else { return "Nobody controls these. See “What could go wrong” below." }
        let rescued = life.setbacks.filter { $0.planBEarliest != nil }.count
        return "If just one goes wrong, " + (worst.earliest.map { "you might not retire until \($0)." } ?? "you might never retire.")
            + " With Plan B, you still could in \(rescued) of the \(life.setbacks.count) cases below."
    }

    private func chip(_ bet: Bet) -> some View {
        Button { opened = bet.decision } label: {
            Text(bet.text)
                .fontWeight(.semibold)
                .foregroundStyle(.primary)
                .lineLimit(1)
                .fixedSize()
                .padding(.horizontal, 12)
                .padding(.vertical, 6)
                .background(Capsule().fill(bet.kind.color.opacity(0.24)))
                .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .help("See and change this")
    }

    var body: some View {
        let bets = life.bets
        VStack(alignment: .leading, spacing: 10) {
            HStack(spacing: 10) {
                Image(systemName: "dice.fill").font(.title2)
                Text("This only works if \(bets.count == 1 ? "this bet pays" : "these \(bets.count) bets pay") off").font(.title3).fontWeight(.semibold)
                Text(risk)
                Spacer(minLength: 0)
            }
            .lineLimit(1)
            ForEach(BetKind.allCases.filter { kind in bets.contains { $0.kind == kind } }, id: \.self) { kind in
                HStack(spacing: 8) {
                    Label(kind.rawValue, systemImage: kind.icon)
                        .fontWeight(.semibold)
                        .foregroundStyle(kind.color)
                        .frame(width: 96, alignment: .leading)
                    ForEach(bets.filter { $0.kind == kind }) { chip($0) }
                }
            }
        }
        .padding(.horizontal, 14)
        .padding(.vertical, 10)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 10).fill(Color.secondary.opacity(0.08)))
        .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(Color.secondary.opacity(0.35)))
    }
}
