import SwiftUI

extension Action {
    var effect: String {
        guard couldStop || canStop else { return "still never retire" }
        guard let months else { return canStop ? "makes it possible" : "never retire" }
        let size = abs(months)
        guard size > 0 else { return "under a month" }
        let years = size / 12
        let parts = [years == 0 ? "" : "\(years) \(years == 1 ? "year" : "years")", size % 12 == 0 ? "" : "\(size % 12) \(size % 12 == 1 ? "month" : "months")"]
        return parts.filter { !$0.isEmpty }.joined(separator: " ") + (months > 0 ? " sooner" : " later")
    }

    var isGood: Bool? {
        guard let months else { return couldStop == canStop ? nil : canStop }
        return months == 0 ? nil : months > 0
    }
}

struct ActionsScreen: View {
    let life: Life
    var scrolls = true
    @EnvironmentObject private var store: Store

    private static let groups: [(title: String, about: String, items: [String])] = [
        ("Spend less", "on anything: rent, eating out, shopping", ["act_spend_less", "act_less_years", "act_wait_years"]),
        ("Spend more", "on anything: rent, trips, a car", ["act_spend_more", "act_more_years", "act_buy"]),
        ("Earn or save more", "", ["act_raise", "act_raise_years", "act_401k"]),
        ("Earn less", "a job that pays less, but that you like more", ["act_earn_less", "act_earn_less_always"]),
    ]

    private var savedBy: Int { min(life.retiring.map(life.start) ?? life.lastAge, life.lastAge) }

    private var nextJob: Int? { life.path.filter { $0.isJob && ($0.value("set:pay") ?? 0) > 0 }.map(life.start).min() }

    private var lowerPaid: String? { life.actions.first { $0.item == "act_raise" }.flatMap { $0.until.isEmpty ? nil : $0.until } }

    private func listed(_ items: [String]) -> [Action] {
        items.filter { $0 != "act_earn_less_always" || nextJob != nil }.compactMap { item in life.actions.first { $0.item == item } }
    }

    private func save(_ item: String, _ value: String) { store.setLife("base", "", item, value) }

    private func amount(_ item: String, _ unit: LifeUnit, width: CGFloat) -> some View {
        AmountField(entry: life.entry(item), unit: unit, width: width) { save(item, $0) }
    }

    @ViewBuilder private func forYears(_ monthly: String, _ middle: String, _ years: String) -> some View {
        Text("Spend")
        MonthlyField(entry: life.entry(monthly), width: 84) { save(monthly, $0) }
        Text(middle)
        amount(years, .age, width: 44)
        Text("years")
    }

    @ViewBuilder private func title(_ item: String) -> some View {
        switch item {
        case "act_spend_less":
            Text("Spend")
            MonthlyField(entry: life.entry(item), width: 84) { save(item, $0) }
            Text("less a month, for good")
        case "act_less_years": forYears("act_less_for_years", "less a month for", item)
        case "act_wait_years":
            Text("Spend \(LifeText.perMonth(life.value("act_spend_less") ?? 0)) less, but wait")
            amount(item, .age, width: 44)
            Text("years to start")
        case "act_spend_more":
            Text("Spend")
            MonthlyField(entry: life.entry(item), width: 84) { save(item, $0) }
            Text("more a month, for good")
        case "act_more_years": forYears("act_more_for_years", "more a month for", item)
        case "act_buy":
            Text("Buy something for")
            amount(item, .dollars, width: 100)
            Text("once, today")
        case "act_earn_less":
            Text("Earn")
            amount(item, .dollars, width: 100)
            Text("less a year" + (nextJob.map { ", until your next job at \($0)" } ?? ", for good"))
        case "act_earn_less_always":
            Text("Earn")
            amount(item, .dollars, width: 100)
            Text("less a year, in every job")
        case "act_raise":
            Text("Earn")
            amount(item, .dollars, width: 100)
            Text("more a year, in every job until " + (lowerPaid.map { "“\($0)”" } ?? "you retire"))
        case "act_raise_years":
            Text("Earn")
            amount("act_raise_for_years", .dollars, width: 100)
            Text("more a year for the next")
            amount(item, .age, width: 44)
            Text("years")
        default:
            Text("Put")
            amount(item, .percent, width: 72)
            Text("of your pay in the 401(k), not \(LifeText.percent(life.value("own_401k") ?? 0))")
        }
    }

    private func about(_ item: String) -> String {
        switch item {
        case "act_spend_less": "For good, in today's money. What you don't spend is invested"
        case "act_less_years": "Starting now, then back to your plan. A roommate, say, or a cheaper place"
        case "act_more_years": "Starting now, then back to your plan. Pricier rent until you buy, say"
        case "act_wait_years": "The same amount less each month, starting later. The gap between this and starting now is what waiting costs"
        case "act_spend_more": "For good, in today's money"
        case "act_buy": "Once, out of your savings"
        case "act_earn_less": "Before tax. Your later jobs still pay what you planned"
        case "act_earn_less_always": "Before tax. This job and every later one, until you retire"
        case "act_raise": "Before tax, on top of what each job in your plan pays. It stops at the first job that pays less than the one before"
        case "act_raise_years": "Before tax, on top of whichever jobs you have in those years. Then back to what you planned"
        default: "At every job, up to the yearly limit of $24,500. It comes out of take-home pay and grows without tax"
        }
    }

    private func row(_ action: Action) -> some View {
        GridRow {
            HStack(spacing: 6) { title(action.item) }.gridColumnAlignment(.leading)
            Text(action.effect)
                .fontWeight(.medium)
                .foregroundStyle(action.isGood.map { $0 ? Palette.good : Palette.critical } ?? .secondary)
                .gridColumnAlignment(.trailing)
            Text((action.saved > 0 ? "+" : "") + LifeText.short(action.saved))
                .foregroundStyle(action.saved == 0 ? .secondary : action.saved > 0 ? Palette.good : Palette.critical)
                .gridColumnAlignment(.trailing)
            AmountBar(amount: action.saved, largest: life.actions.map { abs($0.saved) }.max() ?? 0)
        }
        .frame(height: 40)
        .anchored(action.item)
        .help(about(action.item))
    }

    private var lesson: String? {
        guard let now = life.actions.first(where: { $0.item == "act_spend_less" }), let later = life.actions.first(where: { $0.item == "act_wait_years" }),
            now.saved > later.saved, let monthly = life.value("act_spend_less"), let wait = life.value("act_wait_years"), monthly > 0, wait > 0
        else { return nil }
        return "\(LifeText.perMonth(monthly)) a month is worth \(LifeText.short(now.saved)) by \(savedBy). Waiting \(wait) \(wait == 1 ? "year" : "years") to start costs you \(LifeText.short(now.saved - later.saved)) of that."
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 18) {
                VStack(alignment: .leading, spacing: 6) {
                    Text(lesson ?? "What today's choices do to your plan").font(.system(size: 28, weight: .semibold)).lineLimit(1).minimumScaleFactor(0.5)
                    Text("Each one on its own, on top of your plan and without anything you ticked. Change the amounts to try your own. All in today's money.")
                        .foregroundStyle(.secondary)
                }
                if life.actions.isEmpty {
                    Text("Add your date of birth under “What I want” first.").font(.title3)
                } else {
                    Grid(horizontalSpacing: 36, verticalSpacing: 0) {
                        GridRow {
                            Text("If you")
                            Text(life.retiring == nil ? "" : "You could retire")
                            Text("At \(savedBy), you'd have")
                            Text("")
                        }
                        .font(.callout)
                        .foregroundStyle(.secondary)
                        ForEach(ActionsScreen.groups, id: \.title) { group in
                            GridRow {
                                HStack(alignment: .firstTextBaseline, spacing: 8) {
                                    Text(group.title).fontWeight(.semibold)
                                    Text(group.about).font(.callout).foregroundStyle(.secondary)
                                }
                                .gridCellColumns(4)
                                .gridCellAnchor(.leading)
                            }
                            .padding(.top, 18)
                            .padding(.bottom, 6)
                            ForEach(listed(group.items), id: \.item) { action in
                                Divider()
                                row(action)
                            }
                        }
                    }
                    .font(.title3)
                    .lineLimit(1)
                    HStack(spacing: 6) {
                        Text("To make one real, change it under")
                        Button("Starting expenses") { store.show(decision: "") }.buttonStyle(.link)
                    }
                    .foregroundStyle(.secondary)
                }
            }
            .monospacedDigit()
            .environment(\.highlightsTyped, true)
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
