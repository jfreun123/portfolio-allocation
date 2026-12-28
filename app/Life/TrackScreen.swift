import SwiftUI

extension Track {
    var ahead: Int { saved + earned - plannedSaved - plannedEarned }
    var isLong: Bool { monthsAtPace != nil || ["1 year", "Year to date"].contains(period) }
}

struct TrackScreen: View {
    let life: Life
    let report: Tracks?
    var scrolls = true
    @AppStorage("trackPeriod") private var period = "1 year"

    private var tracks: [Track]? { report?.tracks }

    private var shown: Track? { tracks?.first { $0.period == period } ?? tracks?.last }

    private func headline(_ track: Track) -> String {
        let gap = abs(track.saved - track.plannedSaved)
        let isClose = Double(gap) <= Double(abs(track.plannedSaved)) * 0.05
        if isClose { return "Your saving is on track" }
        return "You put in \(LifeText.short(gap)) \(track.saved > track.plannedSaved ? "more" : "less") than your plan counts on"
    }

    private func moved(_ months: Int) -> String {
        let size = abs(months)
        let years = size / 12
        let parts = [years == 0 ? "" : "\(years) \(years == 1 ? "year" : "years")", size % 12 == 0 ? "" : "\(size % 12) \(size % 12 == 1 ? "month" : "months")"]
        return parts.filter { !$0.isEmpty }.joined(separator: " ") + (months > 0 ? " sooner" : " later")
    }

    private func signed(_ cents: Int) -> String { (cents > 0 ? "+" : "") + Format.dollars(cents) }

    private func row(_ title: String, _ about: String, planned: Int, actual: Int, isTotal: Bool = false) -> some View {
        GridRow {
            VStack(alignment: .leading, spacing: 2) {
                Text(title).fontWeight(isTotal ? .semibold : .regular)
                Text(about).font(.callout).foregroundStyle(.secondary)
            }
            Text(Format.dollars(planned)).fontWeight(isTotal ? .semibold : .regular)
            Text(Format.dollars(actual)).fontWeight(isTotal ? .semibold : .medium)
            Text(actual == planned ? "–" : signed(actual - planned))
                .foregroundStyle(actual == planned ? Color.secondary : actual > planned ? Palette.good : Palette.critical)
        }
        .frame(height: 52)
    }

    private func table(_ track: Track) -> some View {
        Grid(alignment: .trailing, horizontalSpacing: 28, verticalSpacing: 0) {
            GridRow {
                Text("").frame(maxWidth: .infinity, alignment: .leading).gridColumnAlignment(.leading)
                Text("Your plan")
                Text("What happened")
                Text("Difference")
            }
            .font(.callout)
            .foregroundStyle(.secondary)
            .padding(.bottom, 6)
            Divider()
            row("You started with", "in your accounts on \(Format.snapshotLabel(track.from, showsAgo: false))", planned: track.opened, actual: track.opened)
            Divider()
            row("+ Money you put in", "from your pay, less anything you took out", planned: track.plannedSaved, actual: track.saved)
            Divider()
            row("+ Money the market made you", "price changes, dividends and interest", planned: track.plannedEarned, actual: track.earned)
            Divider()
            row(
                "= What you have now", "the three above, added up", planned: track.opened + track.plannedSaved + track.plannedEarned,
                actual: track.opened + track.saved + track.earned, isTotal: true)
        }
        .font(.title3)
        .lineLimit(1)
    }

    @ViewBuilder private func meaning(_ track: Track) -> some View {
        if life.retiring != nil {
            VStack(alignment: .leading, spacing: 6) {
                if let months = track.months {
                    Text(
                        months == 0
                            ? "Being \(LifeText.short(abs(track.ahead))) \(track.ahead < 0 ? "behind" : "ahead") moves your retirement by less than a month."
                            : "Being \(LifeText.short(abs(track.ahead))) \(track.ahead < 0 ? "behind" : "ahead") means you could retire \(moved(months)). Your plan already counts it.")
                }
                if let pace = track.monthsAtPace {
                    Text(
                        "You're putting in \(LifeText.short(track.yearly)) a year and your plan counts on \(LifeText.short(track.yearlyPlanned)) this year. "
                            + (pace == 0 ? "That gap changes nothing." : "Keep that gap up until you retire, and it's \(moved(pace))."))
                } else if !track.isLong {
                    Text("Pick a year or so to see where this pace leads. One bonus or a slow month decides anything shorter.").foregroundStyle(.secondary)
                }
            }
            .fixedSize(horizontal: false, vertical: true)
        }
    }

    private func soFar(_ track: Track) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("So far").font(.title2).fontWeight(.semibold)
            table(track)
            meaning(track)
        }
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 22) {
                if let track = shown {
                    VStack(alignment: .leading, spacing: 8) {
                        Text(headline(track)).font(.system(size: 28, weight: .semibold)).lineLimit(1).minimumScaleFactor(0.5)
                        HStack(spacing: 12) {
                            Picker("Over", selection: $period) {
                                ForEach(tracks ?? []) { Text($0.period).tag($0.period) }
                            }
                            .fixedSize()
                            Text("\(Format.snapshotLabel(track.from)) to \(Format.snapshotLabel(track.to))").foregroundStyle(.secondary)
                            InfoLabel(
                                title: "What this compares",
                                detail: "What you really did, next to what your plan says for this year: how much you put in, and how much the market adds.\n\n"
                                    + "Money you put in is every deposit into the accounts this app tracks, less anything you took out. Money that stayed in checking isn't counted. A company's 401(k) match is, when it shows up.\n\n"
                                    + "It uses your plan as it is today, so changing the plan changes this too. Dollars are as they were, not adjusted for inflation.")
                                .foregroundStyle(.secondary)
                        }
                    }
                    if let goal = report?.goal {
                        SideBySide(minWidth: 560) {
                            soFar(track)
                        } trailing: {
                            GoalPart(life: life, goal: goal)
                        }
                        SavingTipsPart(life: life, goal: goal)
                    } else {
                        soFar(track)
                    }
                } else {
                    Text(tracks == nil ? "Working it out…" : "There's no history to compare yet. Build the weekly history under “Over time”, and add your date of birth under “What I want”.")
                        .font(.title3)
                }
            }
            .monospacedDigit()
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
