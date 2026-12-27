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

struct BetsTable: View {
    let life: Life
    let store: Store

    private var retires: Bool { life.retiring != nil }

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat = 66) -> some View {
        AmountField(entry: life.entry(item), unit: unit, width: width) { store.setLife("base", "", item, $0) }
    }

    private func then(_ setback: Setback, otherwise: String) -> String {
        setback.next.isEmpty ? otherwise : "then “\(setback.next)”"
    }

    @ViewBuilder private func title(_ setback: Setback) -> some View {
        switch setback.bet {
        case "job_never":
            Text("“\(setback.decision)” never happens")
        case "job_short":
            Text("“\(setback.decision)” lasts only")
            field("bad_job_years", .age, width: 40)
            Text("years, " + then(setback, otherwise: "then what you earn now"))
        case "job_lost":
            Text("You lose your job at \(setback.age), " + then(setback, otherwise: "then earn half of it"))
        case "job_late":
            Text("“\(setback.decision)” comes")
            field("bad_job_late", .age, width: 40)
            Text("years late")
        case "kids_early":
            Text("Kids come")
            field("bad_kids_early", .age, width: 40)
            Text("years early")
        case "marry_never":
            Text("You never get married, and nothing else changes")
        case "growth":
            Text("Investments grow")
            field("bad_growth", .percent)
            Text("a year, not \(LifeText.percent(life.value("growth") ?? 0))")
        default:
            Text("Your partner earns only")
            field("bad_partner", .percent)
            Text("of what you expect")
        }
    }

    private func age(_ age: Int?, _ none: String, isBad: Bool) -> some View {
        Text(age.map(String.init) ?? none)
            .foregroundStyle(isBad ? Palette.critical : .primary)
            .frame(width: 120, alignment: .trailing)
    }

    private func row(_ title: some View, runsOut: Int?, earliest: Int?, planB: (runsOut: Int?, earliest: Int?)?) -> some View {
        HStack(spacing: 12) {
            HStack(spacing: 6) { title }.lineLimit(1).frame(width: 470, alignment: .leading)
            age(runsOut, "never", isBad: runsOut != nil)
            if retires { age(earliest, "never", isBad: earliest == nil) }
            if let planB {
                age(retires ? planB.earliest : planB.runsOut, "never", isBad: retires ? planB.earliest == nil : planB.runsOut != nil).fontWeight(.medium)
            } else {
                Text("").frame(width: 120)
            }
        }
        .frame(height: 30)
    }

    private func heading(_ title: String, _ help: String) -> some View {
        Text(title).frame(width: 120, alignment: .trailing).help(help)
    }

    private var planB: some View {
        HStack(spacing: 6) {
            Text("Plan B").fontWeight(.semibold)
            Text("From then on, spend")
            field("plan_b_spending", .percent)
            Text("less on everything but housing and kids' costs")
            if life.path.contains(where: { ($0.value("leave") ?? 0) > 0 }) {
                Text("and leave")
                field("plan_b_leave", .dollars, width: 100)
                Text("behind")
            }
            ForEach(life.path.filter(\.ownsHome).prefix(1)) { home in
                Toggle(
                    "and skip “\(home.name)”",
                    isOn: Binding(
                        get: { life.value("plan_b_skip_home") == 1 },
                        set: { store.setLife("base", "", "plan_b_skip_home", $0 ? "1" : "") })
                )
                .toggleStyle(.checkbox)
                .help("Only counts if you haven't bought it by then. You'd keep paying rent instead, which can cost more than owning")
            }
        }
        .lineLimit(1)
        .padding(.top, 10)
        .help("What you'd do about it, since this part is up to you")
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                Text("What could go wrong").font(.title2).fontWeight(.semibold)
                Text("your bets, one at a time, with everything else going to plan").foregroundStyle(.secondary)
            }
            HStack(spacing: 12) {
                Text("If").frame(width: 470, alignment: .leading)
                heading("Money runs out", life.retiring.map { "Your age if you change nothing and still retire at \(life.start($0))" } ?? "Your age if you change nothing")
                if retires { heading("Can retire at", "The first age your money would last, if you change nothing else") }
                heading("With Plan B", retires ? "The first age you could retire if you did what Plan B says" : "Your age when money runs out if you did what Plan B says")
            }
            .font(.callout)
            .foregroundStyle(.secondary)
            .padding(.top, 12)
            .padding(.bottom, 6)
            Divider()
            row(Text("Every bet pays off").fontWeight(.medium), runsOut: life.steps.last?.runsOut, earliest: life.retiring?.earliest, planB: nil)
            ForEach(life.setbacks) { setback in
                row(
                    HStack(spacing: 6) {
                        Image(systemName: BetKind(setback).icon).foregroundStyle(BetKind(setback).color).frame(width: 20)
                        title(setback)
                    }, runsOut: setback.runsOut, earliest: setback.earliest,
                    planB: (setback.planBRunsOut, setback.planBEarliest))
            }
            Divider()
            planB
        }
        .monospacedDigit()
        .environment(\.highlightsTyped, true)
    }
}
