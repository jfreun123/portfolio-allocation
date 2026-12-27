import SwiftUI

extension Track {
    var ahead: Int { saved + earned - plannedSaved - plannedEarned }
    var isLong: Bool { monthsAtPace != nil || ["1 year", "Year to date"].contains(period) }
}

struct TrackScreen: View {
    let life: Life
    let tracks: [Track]?
    var scrolls = true
    @AppStorage("trackPeriod") private var period = "1 year"

    private var shown: Track? { tracks?.first { $0.period == period } ?? tracks?.last }

    private func headline(_ track: Track) -> String {
        let gap = abs(track.saved - track.plannedSaved)
        let isClose = Double(gap) <= Double(abs(track.plannedSaved)) * 0.05
        if isClose { return "Your saving is on track" }
        return "You saved \(LifeText.short(gap)) \(track.saved > track.plannedSaved ? "more" : "less") than your plan counts on"
    }

    private func moved(_ months: Int) -> String {
        let size = abs(months)
        let years = size / 12
        let parts = [years == 0 ? "" : "\(years) \(years == 1 ? "year" : "years")", size % 12 == 0 ? "" : "\(size % 12) \(size % 12 == 1 ? "month" : "months")"]
        return parts.filter { !$0.isEmpty }.joined(separator: " ") + (months > 0 ? " sooner" : " later")
    }

    private func signed(_ cents: Int) -> String { (cents > 0 ? "+" : "") + Format.dollars(cents) }

    private func row(_ title: String, _ help: String, planned: Int, actual: Int) -> some View {
        GridRow {
            Text(title).help(help)
            Text(Format.dollars(planned))
            Text(Format.dollars(actual)).fontWeight(.medium)
            Text(signed(actual - planned)).foregroundStyle(actual == planned ? Color.secondary : actual > planned ? Palette.good : Palette.critical)
        }
        .frame(height: 34)
    }

    private func table(_ track: Track) -> some View {
        Grid(alignment: .trailing, horizontalSpacing: 48, verticalSpacing: 0) {
            GridRow {
                Text("").gridColumnAlignment(.leading)
                Text("Your plan")
                Text("What happened")
                Text("Difference")
            }
            .font(.callout)
            .foregroundStyle(.secondary)
            Divider()
            row("You saved", "Everything you put into your accounts, less what you took out", planned: track.plannedSaved, actual: track.saved)
            Divider()
            row("Investments made", "Price moves, dividends and interest. You don't control this part", planned: track.plannedEarned, actual: track.earned)
            Divider()
            row(
                "Worth now", "What you'd have if the plan had been right, and what you do have", planned: track.opened + track.plannedSaved + track.plannedEarned,
                actual: track.opened + track.saved + track.earned)
        }
        .font(.title3)
        .fixedSize()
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
                        "You're saving \(LifeText.short(track.yearly)) a year and your plan counts on \(LifeText.short(track.yearlyPlanned)) this year. "
                            + (pace == 0 ? "That gap changes nothing." : "Keep that gap up until you retire, and it's \(moved(pace))."))
                } else if !track.isLong {
                    Text("Pick a year or so to see where this pace leads. One bonus or a slow month decides anything shorter.").foregroundStyle(.secondary)
                }
            }
            .fixedSize(horizontal: false, vertical: true)
        }
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 22) {
                if let track = shown {
                    VStack(alignment: .leading, spacing: 8) {
                        Text(headline(track)).font(.system(size: 28, weight: .semibold))
                        HStack(spacing: 12) {
                            Picker("Over", selection: $period) {
                                ForEach(tracks ?? []) { Text($0.period).tag($0.period) }
                            }
                            .fixedSize()
                            Text("\(Format.snapshotLabel(track.from)) to \(Format.snapshotLabel(track.to))").foregroundStyle(.secondary)
                            InfoLabel(
                                title: "What this compares",
                                detail: "What you really did, next to what your plan says for this year: how much you save, and how much your investments grow.\n\n"
                                    + "Saved is every deposit into the accounts this app tracks, less anything you took out. Money that stayed in checking isn't counted. A company's 401(k) match is, when it shows up.\n\n"
                                    + "It uses your plan as it is today, so changing the plan changes this too. Dollars are as they were, not adjusted for inflation.")
                                .foregroundStyle(.secondary)
                        }
                    }
                    table(track)
                    meaning(track)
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
