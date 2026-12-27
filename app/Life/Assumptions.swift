import SwiftUI

enum BetKind: String, CaseIterable {
    case work = "Work"
    case family = "Family"
    case health = "Health"
    case money = "Money"

    init(_ setback: Setback) {
        switch setback.bet {
        case "growth", "growth_more", "flat", "crash", "inflation", "inflation_less", "creep", "creep_less", "benefits", "windfall", "home_cost", "home_help": self = .money
        case "health", "parent", "old_care": self = .health
        case "side": self = .work
        case let bet where bet.hasPrefix("job"): self = .work
        default: self = .family
        }
    }

    var color: Color {
        switch self {
        case .work: Palette.workBet
        case .family: Palette.familyBet
        case .health: Palette.healthBet
        case .money: Palette.moneyBet
        }
    }

    var icon: String {
        switch self {
        case .work: "briefcase.fill"
        case .family: "heart.fill"
        case .health: "cross.case.fill"
        case .money: "chart.line.uptrend.xyaxis"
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
    static let expected = "@expected"
    static let expectedTitle = "Expected parameters"
    static let nowTitle = "Starting expenses"

    var bets: [Bet] { workBets + familyBets + healthBets + moneyBets }

    private func setback(_ bets: String...) -> Setback? { setbacks.first { bets.contains($0.bet) } }

    private var workBets: [Bet] {
        var found: [Bet] = []
        if setback("job_lost") != nil {
            let next = path.filter(\.isJob).map(start).min()
            found.append(Bet(kind: .work, text: "You keep your \(LifeText.short(pay.total)) job" + (next.map { " until \($0)" } ?? ""), decision: Life.expected))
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
            if let savings = path.first(where: { $0.name == name })?.value("partner_savings"), savings > 0 {
                found.append(Bet(kind: .family, text: "They bring \(LifeText.short(savings)) in savings", decision: name))
            }
        }
        if let marriage = setback("divorce") {
            found.append(Bet(kind: .family, text: "You stay married", decision: marriage.decision))
        }
        if let kids = setback("kids_early") {
            found.append(Bet(kind: .family, text: "Your first kid comes at \(kids.age)", decision: kids.decision))
        }
        if let kids = setback("kids_cost") {
            found.append(Bet(kind: .family, text: "Raising your kids costs \(LifeText.short(kids.amount)) in all, housing aside", decision: kids.decision))
        }
        return found
    }

    private var healthBets: [Bet] {
        setback("health") == nil
            ? []
            : [
                Bet(kind: .health, text: "You have no major health problem", decision: Life.expected),
                Bet(kind: .health, text: "Nobody needs years of care", decision: Life.expected),
            ]
    }

    private var moneyBets: [Bet] {
        var found: [Bet] = []
        if setback("growth") != nil {
            found.append(Bet(kind: .money, text: "Investments grow \(LifeText.percent(value("growth") ?? 0)) a year", decision: Life.expected))
        }
        if let crash = setback("crash") {
            found.append(Bet(kind: .money, text: "No crash when you stop working at \(crash.age)", decision: crash.decision))
        }
        if setback("inflation") != nil {
            found.append(Bet(kind: .money, text: "Inflation is \(LifeText.percent(inflation))", decision: Life.expected))
        }
        if setback("creep") != nil {
            let creep = value("creep") ?? 0
            found.append(Bet(kind: .money, text: creep == 0 ? "Your spending only follows inflation" : "Your spending creeps up only \(LifeText.percent(creep)) a year", decision: Life.expected))
        }
        if let home = setback("home_cost"), let price = path.first(where: { $0.name == home.decision })?.value("asset_price") {
            found.append(Bet(kind: .money, text: "Your home costs \(LifeText.short(price))", decision: home.decision))
        }
        if let benefits = setback("benefits") {
            found.append(Bet(kind: .money, text: "Social Security still pays at \(benefits.age)", decision: benefits.decision))
        }
        return found
    }

    func bet(on name: String) -> BetKind? {
        name == Life.expected ? .money : bets.first { $0.decision == name }?.kind
    }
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

struct Wrapped: Layout {
    private let gap: CGFloat = 8

    private func arrange(_ subviews: Subviews, within width: CGFloat) -> (places: [CGPoint], size: CGSize) {
        var places: [CGPoint] = []
        var next = CGPoint.zero
        var size = CGSize.zero
        for subview in subviews {
            let item = subview.sizeThatFits(.unspecified)
            if next.x > 0, next.x + item.width > width {
                next = CGPoint(x: 0, y: size.height + gap)
            }
            places.append(next)
            size = CGSize(width: max(size.width, next.x + item.width), height: max(size.height, next.y + item.height))
            next.x += item.width + gap
        }
        return (places, size)
    }

    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        arrange(subviews, within: proposal.width ?? .infinity).size
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        for (subview, place) in zip(subviews, arrange(subviews, within: bounds.width).places) {
            subview.place(at: CGPoint(x: bounds.minX + place.x, y: bounds.minY + place.y), proposal: .unspecified)
        }
    }
}

struct BetsBanner: View {
    let life: Life
    @Binding var opened: String

    private var risk: String {
        guard life.retiring?.earliest != nil, let worst = life.worstBet else { return "Nobody controls these. Try them out under “How your bets could turn out”." }
        return "If just one goes wrong, " + (worst.alone.earliest.map { "you might not retire until \($0)." } ?? "you might never retire.")
            + " Try them out under “How your bets could turn out”."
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
                HStack(alignment: .top, spacing: 8) {
                    Label(kind.rawValue, systemImage: kind.icon)
                        .fontWeight(.semibold)
                        .foregroundStyle(kind.color)
                        .frame(width: 96, height: 28, alignment: .leading)
                    Wrapped { ForEach(bets.filter { $0.kind == kind }) { chip($0) } }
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
