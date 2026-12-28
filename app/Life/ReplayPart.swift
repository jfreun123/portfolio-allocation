import SwiftUI

extension Replay {
    var failed: [ReplayStart] { starts.filter { $0.runsOut != nil } }
    var lasted: Int { starts.count - failed.count }
    var isBrokeFirst: Bool { !starts.isEmpty && starts.allSatisfy { ($0.runsOut ?? .max) <= age } }
    var worst: ReplayStart? { failed.min { ($0.runsOut ?? 0) < ($1.runsOut ?? 0) } }
}

struct ReplayPart: View {
    let life: Life
    let replay: Replay
    let years: (Int) -> [ReplayYear]
    let use: (Int) -> Void
    @State private var picked: Int?
    @State private var shown: [ReplayYear] = []
    @State private var hovered: ReplayStart?

    init(life: Life, replay: Replay, picked: Int? = nil, years: @escaping (Int) -> [ReplayYear], use: @escaping (Int) -> Void) {
        self.life = life
        self.replay = replay
        self.years = years
        self.use = use
        _picked = State(initialValue: picked)
        _shown = State(initialValue: picked.map(years) ?? [])
    }

    private static let height: CGFloat = 96
    private static let barWidth: CGFloat = 8
    private static let gap: CGFloat = 2

    private var method: String {
        "Your plan grows by the same amount every year. Real markets don't, and a bad stretch right after you stop work hurts most.\n\n"
            + "This retires you into each year since \(replay.starts.first?.year ?? 0) and lives through what stocks and bonds really did next. Until you retire, and after the record ends, savings grow as planned.\n\n"
            + "The long-run average is set to match your plan's growth, so only the order of good and bad years is real. US markets did better than you're counting on, and using them as they were would make this look safer than it is.\n\n"
            + "The bars show whether the money lasts, not whether you'd leave anything behind. Later start years have less real history to live through, so they tell you less."
    }

    private var summary: String {
        if let hovered { return outcome(hovered) }
        if picked != nil { return "" }
        guard let worst = replay.worst, let age = worst.runsOut else { return "Even the worst start didn't run out." }
        return "The worst was \(String(worst.year)): the money ran out at \(age)."
    }

    private func outcome(_ start: ReplayStart) -> String {
        "Retiring into \(String(start.year)): " + (start.runsOut.map { "the money runs out at \($0)" } ?? "the money lasts to \(life.lastsTo)")
    }

    private func length(_ start: ReplayStart) -> CGFloat {
        guard let age = start.runsOut else { return ReplayPart.height }
        let share = Double(age - replay.age) / Double(max(life.lastsTo - replay.age, 1))
        return max(ReplayPart.height * share, 4)
    }

    private func pick(_ year: Int?) {
        picked = year
        shown = year.map(years) ?? []
    }

    private func step(_ change: Int) {
        guard let picked, replay.starts.contains(where: { $0.year == picked + change }) else { return }
        pick(picked + change)
    }

    @ViewBuilder private var detail: some View {
        if let picked, let start = replay.starts.first(where: { $0.year == picked }) {
            VStack(alignment: .leading, spacing: 12) {
                HStack(spacing: 10) {
                    Button { step(-1) } label: { Image(systemName: "chevron.left") }.help("The year before")
                    Button { step(1) } label: { Image(systemName: "chevron.right") }.help("The year after")
                    Text(outcome(start)).font(.title3).fontWeight(.semibold)
                    Spacer()
                    Button("Close") { pick(nil) }.help("Hides this year")
                }
                ReplayYearsView(years: shown, retiresAt: replay.age, lastsTo: life.lastsTo)
            }
            .padding(16)
            .background(Color.secondary.opacity(0.07), in: RoundedRectangle(cornerRadius: 10))
        } else {
            Text("Click a bar to see that market year by year.").font(.callout).foregroundStyle(.secondary)
        }
    }

    private var bars: some View {
        HStack(alignment: .bottom, spacing: ReplayPart.gap) {
            ForEach(replay.starts) { start in
                UnevenRoundedRectangle(topLeadingRadius: 3, topTrailingRadius: 3)
                    .fill(start.runsOut == nil ? Color.secondary.opacity(hovered?.id == start.id ? 0.7 : 0.35) : Palette.critical.opacity(hovered?.id == start.id ? 0.7 : 1))
                    .frame(width: ReplayPart.barWidth, height: length(start))
                    .frame(width: ReplayPart.barWidth, height: ReplayPart.height, alignment: .bottom)
                    .contentShape(Rectangle())
                    .overlay(alignment: .bottom) {
                        if picked == start.year { Capsule().fill(Color.accentColor).frame(height: 3).offset(y: 5) }
                    }
                    .onTapGesture { pick(picked == start.year ? nil : start.year) }
                    .help("Click to see \(String(start.year)) year by year")
                    .accessibilityAddTraits(.isButton)
                    .onHover { hovered = $0 ? start : hovered?.id == start.id ? nil : hovered }
                    .accessibilityLabel(outcome(start))
            }
        }
    }

    private var decades: some View {
        ZStack(alignment: .topLeading) {
            ForEach(Array(replay.starts.enumerated()).filter { $0.element.year % 10 == 0 }, id: \.offset) { place, start in
                Text(String(start.year))
                    .fixedSize()
                    .frame(width: 0, alignment: .center)
                    .offset(x: (CGFloat(place) + 0.5) * (ReplayPart.barWidth + ReplayPart.gap))
            }
        }
        .font(.caption)
        .foregroundStyle(.secondary)
        .frame(height: 16, alignment: .topLeading)
    }

    @ViewBuilder private var safe: some View {
        if let age = replay.safeAge {
            if age <= replay.age {
                Text("That's at least 9 in 10, so \(replay.age) holds up.").foregroundStyle(.secondary)
            } else {
                Text("To make it in 9 out of 10, retire at \(age).")
                Button("Use \(age)") { use(age) }.help("Sets the age you retire to \(age)")
            }
        } else {
            Text("No age makes it in 9 out of 10.").foregroundStyle(Palette.critical)
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(alignment: .firstTextBaseline, spacing: 10) {
                Text("If you retired into a real market").font(.title2).fontWeight(.semibold)
                InfoLabel(title: "How it's worked out", detail: method).foregroundStyle(.secondary)
            }
            if replay.isBrokeFirst {
                Text("Your money runs out before you'd retire at \(replay.age), so no market could save this plan.").foregroundStyle(Palette.critical)
            } else {
                chart
            }
        }
    }

    @ViewBuilder private var chart: some View {
        HStack(spacing: 8) {
            Text("Retiring at \(replay.age), your money lasts in \(replay.lasted) of \(replay.starts.count) starts.").fontWeight(.medium)
            safe
        }
        .frame(height: 24)
        bars
        decades
        HStack(spacing: 18) {
            Label("Lasts to \(life.lastsTo)", systemImage: "square.fill").labelStyle(KeyStyle(color: .secondary.opacity(0.35)))
            Label("Runs out. The shorter the bar, the sooner", systemImage: "square.fill").labelStyle(KeyStyle(color: Palette.critical))
            Text(summary).foregroundStyle(hovered == nil ? .secondary : .primary)
        }
        .font(.callout)
        detail.onChange(of: replay.age) { pick(picked) }
    }
}

private struct KeyStyle: LabelStyle {
    let color: Color

    func makeBody(configuration: Configuration) -> some View {
        HStack(spacing: 5) {
            configuration.icon.foregroundStyle(color).font(.caption)
            configuration.title.foregroundStyle(.secondary)
        }
    }
}
