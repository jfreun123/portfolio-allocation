import Charts
import SwiftUI

struct LifeScreen: View {
    let life: Life
    var scrolls = true
    @EnvironmentObject private var store: Store
    @Environment(\.colorScheme) private var colorScheme
    @AppStorage("lifeShowsCrash") private var showsCrash = false
    @State private var opened = ""
    @State private var newExpense = ""
    @State private var isDeleting = false
    @State private var isNaming: Naming?
    @State private var gives: Set<String> = []
    @State private var isAskingBirth = false
    @State private var showsYnab = false
    @State private var showsDetails = false
    @State private var showsBudget = false
    @State private var showsYears = false
    @State private var isWide = true
    @State private var birth = Date()

    private static let today = ""
    private static let kidItems = ["kids_daycare", "kids_tuition", "kids_school", "kids_college"]
    private static let schools = [("Public", 0), ("Public with a tutor", 6_000), ("Religious", 11_000), ("Private", 70_000)]
    private static let colleges = [("Public, in state", 31_000), ("Public, out of state", 51_000), ("Private", 65_500)]
    private static let groupStarts = ["Pay more rent", "One-time money"]
    private static let onlyOnce = ["Retire / FI", "Social Security", "Have kids"]
    private static let ownAmount = -1
    private static let rent = "set:expense:Rent / owning"

    private enum Unit { case age, dollars, percent }
    private enum Naming { case expense, decision }
    private enum Ending: Hashable { case good, years, age, decision(String) }

    private struct Point: Identifiable {
        let step: Int
        let age: Int
        let dollars: Double
        var id: String { "\(step)|\(age)" }
    }

    private var lastAge: Int { life.steps.first?.years.last?.age ?? 65 }
    private var inflation: Int { life.value("raise") ?? 0 }
    private var retiring: Decision? {
        life.decisions.filter { $0.isOn && $0.isJob && value($0, "set:pay") == 0 && start($0) <= lastAge }.max { start($0) < start($1) }
    }
    private var isChanged: Bool { life.steps.count > 1 }
    private var crash: LifeStep? { showsCrash ? life.crashed.first : nil }
    private var plan: LifeStep? { crash ?? life.steps.last }
    private var color: Color { Palette.categorical(0, colorScheme) }

    private func worth(_ year: LifeYear) -> Int { year.netWorthToday }
    private func ending(_ step: LifeStep?) -> Int { step?.years.last.map(worth) ?? 0 }

    private func short(_ cents: Int) -> String {
        let dollars = Double(abs(cents)) / 100
        let sign = cents < 0 ? "-" : ""
        if dollars >= 999_950 { return String(format: "%@$%.1fM", sign, dollars / 1_000_000) }
        if dollars >= 1_000 { return String(format: "%@$%.0fK", sign, dollars / 1_000) }
        return String(format: "%@$%.0f", sign, dollars)
    }

    private func result(_ step: LifeStep) -> String {
        step.runsOut.map { "$0 at \($0)" } ?? short(ending(step))
    }

    private func headline(_ decision: Decision) -> String {
        guard let age = decision.earliest else { return "With this plan, there's no age you can retire" }
        guard let safe = decision.earliestSafe else { return "You can retire at \(age), but not if the market crashes then" }
        return safe == age ? "You can retire at \(age), even if the market crashes then" : "You can retire at \(age), or \(safe) if the market crashes then"
    }

    private var outlook: String {
        let home = plan?.years.last?.assetsToday ?? 0
        let result = plan?.runsOut.map { "you'd run out of money at \($0)" }
            ?? "you'd have about \(short(ending(plan))) at \(lastAge)" + (home > 0 ? ", plus a home worth \(short(home))" : "") + ", in today's dollars"
        let when = retiring.map { "Retiring at \(start($0))" } ?? (isChanged ? "With these decisions" : "If nothing changes")
        return when + (crash != nil ? " into a \(fall) crash, " : ", ") + result + "."
    }

    private var answer: some View {
        let isShort = plan?.runsOut != nil
        let wanted = life.decisions.filter(\.isOn).compactMap { value($0, "leave") }.max() ?? 0
        return VStack(alignment: .leading, spacing: 6) {
            Text(retiring.map(headline) ?? outlook)
                .font(.system(size: 28, weight: .semibold))
                .foregroundStyle(retiring.map { $0.earliest == nil } ?? isShort ? Palette.critical : .primary)
                .fixedSize(horizontal: false, vertical: true)
                .help(
                    "The first age your money lasts to \(life.lastsTo)" + (wanted > 0 ? " with \(short(wanted)) left in today's dollars" : "")
                        + ", keeping the rest of your plan where it is. A crash means losing \(fall) the year you stop working")
            HStack(spacing: 14) {
                if retiring != nil { Text(outlook).foregroundStyle(isShort ? Palette.critical : .primary) }
                InfoLabel(
                    title: "What that means",
                    detail: "Type what things cost now. The plan raises pay and prices together, by \(plain(inflation)) a year, and shows every result as what it would buy today.\n\nEvery change is worked out twice, two different ways. You'll see a warning if they ever disagree.")
                    .foregroundStyle(.secondary)
            }
            .lineLimit(1)
            if let age = life.mistake {
                alert("The app works this plan out twice, and the two disagree from \(age). Don't rely on these numbers.")
            }
        }
        .monospacedDigit()
        .frame(maxWidth: .infinity, alignment: .leading)
    }

    private func alert(_ text: String) -> some View {
        HStack(alignment: .firstTextBaseline, spacing: 6) {
            Image(systemName: "exclamationmark.triangle.fill").foregroundStyle(Palette.warning)
            Text(text).fixedSize(horizontal: false, vertical: true)
        }
        .font(.callout)
    }

    private func start(_ decision: Decision) -> Int {
        max(decision.fromAge ?? 0, life.currentAge ?? 0)
    }

    private func move(_ decision: Decision, to entered: String) {
        let from = max(Int(entered) ?? decision.fromAgeFallback ?? 0, life.currentAge ?? 0)
        let length = decision.forYears != nil ? nil : decision.untilAge.map { max($0 - start(decision), 1) }
        store.setLife("decision", decision.name, "from_age", entered)
        if let length, store.notice == nil {
            store.setLife("decision", decision.name, "until_age", String(min(from + length, 120)))
        }
    }

    private func partnerPay(_ decision: Decision) -> Int? {
        value(decision, "partner_comp") ?? value(decision, "partner_pay")
    }

    private func nextPartnerJob(_ decision: Decision) -> Int? {
        life.decisions.filter { $0.isOn && $0.name != decision.name && value($0, "partner_pay") != nil && start($0) > start(decision) }.map(start).min()
    }

    private var events: [(Int, String)] {
        let onPath = life.steps.dropFirst()
        let ends = onPath.compactMap { step -> (Int, String)? in
            guard let decision = life.decisions.first(where: { $0.name == step.decision }) else { return nil }
            let next = life.decisions.first { $0.isOn && $0.name == decision.untilDecision }
            guard let age = decision.untilAge ?? next.map(start), age > fork(step) else { return nil }
            return (age, "\(decision.name) ends")
        }
        let college = life.decisions.filter { $0.isOn && (value($0, "kids_college") ?? 0) > 0 }.map { (start($0) + 18, "College starts") }
        let stops = life.decisions.filter { $0.isOn && (partnerPay($0) ?? 0) > 0 }.compactMap { job in
            value(job, "partner_until").flatMap { until in
                until > start(job) && until < nextPartnerJob(job) ?? .max ? (until, "Partner stops working") : nil
            }
        }
        let fallen = crash.map { [(fork($0), "Crash, down \(fall)")] } ?? []
        return onPath.map { (fork($0), $0.decision) } + ends + college + stops + fallen
    }

    private func fork(_ step: LifeStep) -> Int {
        let first = life.currentAge ?? 0
        return max(life.decisions.first { $0.name == step.decision }?.fromAge ?? first, first)
    }


    private func open(at age: Int) {
        let near = life.steps.dropFirst().filter { abs(fork($0) - age) <= 1 }
        guard let closest = near.map({ abs(fork($0) - age) }).min() else { return }
        let names = near.filter { abs(fork($0) - age) == closest }.map(\.decision)
        let next = names.firstIndex(of: opened).map { ($0 + 1) % names.count } ?? 0
        opened = names[next]
    }

    private func key(_ name: String, _ step: LifeStep?, _ line: Color, help: String) -> some View {
        HStack(spacing: 7) {
            Path { path in
                path.move(to: CGPoint(x: 1, y: 5))
                path.addLine(to: CGPoint(x: 23, y: 5))
            }
            .stroke(line, style: StrokeStyle(lineWidth: 3, lineCap: .round))
            .frame(width: 24, height: 10)
            Text(name)
            Text(short(ending(step))).foregroundStyle(.secondary)
        }
        .lineLimit(1)
        .help(help)
    }

    private var legend: some View {
        HStack(spacing: 24) {
            key(crash != nil ? "Your plan with a crash" : isChanged ? "Your plan" : "What I do now", plan, color, help: "Every decision that is switched on")
            if isChanged {
                key("If nothing changed", life.steps.first, Color.secondary.opacity(0.45), help: "What you do now, with no decisions, all the way to \(lastAge)")
            }
            Text("Savings at each age, in today's dollars").foregroundStyle(.secondary)
        }
        .font(.callout)
        .monospacedDigit()
        .frame(height: 18)
    }

    private var chart: some View {
        let main = [life.steps.first, plan].compactMap { $0 }.flatMap(\.years).map { Double(worth($0)) / 100 }
        let top = max(main.max() ?? 0, 1) * 1.05
        let bottom = min(main.min() ?? 0, 0) * 1.05
        let lines = [(0, isChanged ? life.steps.first : nil), (1, plan)]
        let points = lines.flatMap { index, step in
            (step?.years ?? []).map { Point(step: index, age: $0.age, dollars: Double(worth($0)) / 100) }
        }
        let first = life.currentAge ?? 0
        let before = Dictionary((life.steps.first?.years ?? []).map { ($0.age, worth($0)) }, uniquingKeysWith: { $1 })
        let changes = Dictionary(events, uniquingKeysWith: { "\($0), \($1)" })
        let notes = Dictionary(
            (plan?.years ?? []).map { year in
                (year.age, ChartNote(
                    title: "\(short(worth(year))) at \(year.age), in today's dollars",
                    detail: [isChanged ? before[year.age].map { "\(short($0)) if nothing changed" } : nil, changes[year.age]]
                        .compactMap { $0 }.joined(separator: "\n")))
            }, uniquingKeysWith: { $1 })
        return Chart {
            ForEach(points) { point in
                LineMark(
                    x: .value("Age", point.age), y: .value("Net worth", point.dollars),
                    series: .value("Step", point.step)
                )
                .lineStyle(StrokeStyle(lineWidth: point.step == 1 ? 3 : 2, lineCap: .round, lineJoin: .round))
                .foregroundStyle(point.step == 1 ? color : Color.secondary.opacity(0.45))
            }
            ForEach(life.steps.dropFirst(), id: \.decision) { step in
                if let year = plan?.years.first(where: { $0.age == fork(step) }) {
                    PointMark(x: .value("Age", year.age), y: .value("Net worth", Double(worth(year)) / 100))
                        .symbolSize(step.decision == opened ? 190 : 60)
                        .foregroundStyle(color)
                }
            }
        }
        .chartOverlay { proxy in
            ChartHover(proxy: proxy, ages: first...max(lastAge, first + 1), notes: notes, select: open)
        }
        .chartXScale(domain: first...max(lastAge, first + 1))
        .chartYScale(domain: bottom...top)
        .chartYAxis {
            AxisMarks { value in
                AxisGridLine().foregroundStyle(Color.secondary.opacity(0.2))
                AxisValueLabel {
                    if let dollars = value.as(Double.self) { Text(short(Int(dollars * 100))) }
                }
            }
        }
        .chartXAxis {
            AxisMarks { value in
                AxisValueLabel {
                    if let age = value.as(Int.self) { Text("Age \(age)") }
                }
            }
        }
        .frame(height: 280)
    }

    private func change(_ step: LifeStep) -> String {
        guard let other = life.without.first(where: { $0.decision == step.decision }) else { return "" }
        let difference = ending(life.steps.last) - ending(other)
        return difference == 0 ? "no change" : (difference > 0 ? "+" : "") + short(difference)
    }

    private func outcome(_ step: LifeStep?) -> some View {
        let isFirst = step?.decision.isEmpty == true
        let isLater = step.map { !isFirst && (fork($0) > lastAge || (fork($0) == lastAge && change($0) == "no change")) } ?? false
        let breaks = !isFirst && life.steps.last?.runsOut != nil
            && step.map { step in life.without.contains { $0.decision == step.decision && $0.runsOut == nil } } ?? false
        return Text(isLater ? "after \(lastAge)" : step.map { isFirst ? result($0) : change($0) } ?? "")
            .foregroundStyle(breaks || (isFirst && step?.runsOut != nil) ? Palette.critical : isFirst ? .primary : .secondary)
            .help(
                isFirst ? "Where you end up if nothing changes"
                    : isLater ? "This makes no difference by the last age shown. Raise Look ahead to age, under What I do now, to see it"
                    : breaks ? "Without this, your money wouldn't run out"
                    : "How much more or less you end up with than the same plan without this")
    }

    private func row(_ name: String, title: String, step: LifeStep?, decision: Decision? = nil) -> some View {
        let isOpen = opened == name
        return HStack(spacing: 12) {
            if let decision {
                Button {
                    store.setLife("decision", decision.name, "on", decision.isOn ? "0" : "1")
                } label: {
                    Image(systemName: decision.isOn ? "checkmark.circle.fill" : "circle")
                        .font(.title2)
                        .foregroundStyle(decision.isOn ? color : Color.secondary)
                        .frame(width: 26, height: 26)
                        .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .help(decision.isOn ? "Take this off your path" : "Put this on your path")
            } else {
                Image(systemName: "person.circle.fill").font(.title2).foregroundStyle(color).frame(width: 26, height: 26)
            }
            Button { opened = name } label: {
                Text(title).fontWeight(.medium).frame(width: 158, alignment: .leading).contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .help("See and change this")
            Group {
                if let decision {
                    EditCell(text: typedAge(decision), prompt: defaultAge(decision), width: 48, isWholeNumber: true, fontSize: 15) {
                        move(decision, to: $0)
                    }
                    .help("The age this starts")
                } else {
                    EditCell(
                        text: written(life.value("current_age"), .age), prompt: written(life.ageFromBirth, .age), width: 48,
                        isWholeNumber: true, fontSize: 15
                    ) { store.setLife("base", "", "current_age", $0) }
                    .help("Your age, from your date of birth. Type another to try it, or clear it to go back")
                }
            }
            .frame(width: 48)
            Text(ends(decision).0)
                .font(ends(decision).0.count > 3 ? .callout : .title3)
                .foregroundStyle(.secondary)
                .frame(width: 58, alignment: .leading)
                .help(ends(decision).1)
            Button { opened = name } label: {
                HStack(spacing: 6) {
                    Spacer(minLength: 0)
                    if let decision, !decision.warning.isEmpty {
                        Image(systemName: "exclamationmark.triangle.fill")
                            .font(.callout)
                            .foregroundStyle(Palette.warning)
                            .help(decision.warning)
                    }
                    outcome(step)
                }
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
        }
        .font(.title3)
        .monospacedDigit()
        .lineLimit(1)
        .padding(.horizontal, 10)
        .frame(height: 42)
        .background(RoundedRectangle(cornerRadius: 8).fill(isOpen ? color.opacity(0.18) : .clear))
        .opacity(decision?.isOn == false && !isOpen ? 0.6 : 1)
    }

    private func isOnce(_ decision: Decision) -> Bool {
        !decision.effects.isEmpty && decision.effects.allSatisfy { ["one_off", "market_drop"].contains($0.item) }
    }

    private func newRent(_ decision: Decision) -> Decision? {
        guard decision.isOn, decision.effects.allSatisfy({ $0.item == LifeScreen.rent }), !decision.effects.isEmpty else { return nil }
        return life.decisions
            .filter { $0.isOn && $0.name != decision.name && start($0) > start(decision) && effect($0, LifeScreen.rent) != nil }
            .min { start($0) < start($1) }
    }

    private func ends(_ decision: Decision?) -> (String, String) {
        guard let decision else {
            let job = life.decisions.filter { $0.isOn && $0.isJob }.map(start).min()
            return job.map { (String($0), "Your job now ends at \($0), when the next one starts. Your other costs carry on until a decision changes them") }
                ?? ("for good", "Nothing on your path ends this")
        }
        if isOnce(decision) { return ("once", "Happens once, at \(start(decision))") }
        if value(decision, "partner_pay") != nil {
            let end = min(nextPartnerJob(decision) ?? .max, value(decision, "partner_until") ?? .max)
            return end == .max ? ("for good", "Never ends") : (String(end), "Their next change, or when they stop working")
        }
        let end = endAge(decision)
        if let next = newRent(decision), start(next) < end ?? .max {
            return (String(start(next)), "“\(next.name)” sets your rent from \(start(next)). If that ends, this rent comes back")
        }
        return end.map { (String($0), "Ends when you turn \($0), so its last full year is \($0 - 1)") } ?? ("for good", "Never ends")
    }

    private var offered: [String] {
        life.templates.filter { template in
            !(LifeScreen.onlyOnce.contains(template) && life.decisions.contains { $0.kind == template })
                && (template != "Partner changes jobs" || life.decisions.contains { value($0, "partner_comp") != nil })
        }
    }

    private var timeline: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack {
                Text("Your decisions").font(.title2).fontWeight(.semibold)
                Spacer()
                Menu("Add a decision") {
                    ForEach(offered, id: \.self) { template in
                        if LifeScreen.groupStarts.contains(template) { Divider() }
                        Button(template) { if let name = store.addDecision(template) { opened = name } }
                    }
                }
                .fixedSize()
                .help("Pick the closest one; everything about it can be changed")
            }
            .padding(.bottom, 6)
            HStack(alignment: .bottom, spacing: 12) {
                Color.clear.frame(width: 196, height: 1)
                Text("Starts").frame(width: 48, alignment: .trailing)
                Text("Ends").frame(width: 58, alignment: .leading)
                Text("At \(lastAge)" + (crash == nil ? "" : ", no crash") + ",\nin today's dollars")
                    .multilineTextAlignment(.trailing)
                    .frame(maxWidth: .infinity, alignment: .trailing)
            }
            .font(.caption)
            .foregroundStyle(.secondary)
            .padding(.horizontal, 10)
            row(LifeScreen.today, title: "What I do now", step: life.steps.first)
            ForEach(life.decisions.sorted { start($0) < start($1) }) { decision in
                Divider()
                row(
                    decision.name, title: decision.name,
                    step: life.steps.first { !$0.decision.isEmpty && $0.decision == decision.name }, decision: decision)
            }
        }
    }

    private var tallest: CGFloat {
        CGFloat(life.base.filter { $0.item.hasPrefix("expense:") }.count * 28 + 178)
    }

    private var settings: some View {
        Group {
            if isWide {
                HStack(alignment: .top, spacing: 24) {
                    Sealed { timeline.frame(width: 450) }
                    Sealed { panel }
                }
            } else {
                VStack(alignment: .leading, spacing: 20) {
                    Sealed { timeline }
                    Sealed { panel }
                }
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .background {
            GeometryReader { space in
                Color.clear
                    .onAppear { isWide = space.size.width >= 1144 }
                    .onChange(of: space.size.width) { isWide = space.size.width >= 1144 }
            }
        }
    }

    private var panel: some View {
        let decision = life.decisions.first { $0.name == opened }
        return VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 14) {
                Text(decision?.name ?? "What I do now").font(.headline).lineLimit(1)
                Spacer()
                if let decision {
                    controls(decision)
                } else {
                    Button("Fill in from YNAB…") { showsYnab = true }
                        .help("Replace these expenses with what you really spent over the last 12 months")
                        .sheet(isPresented: $showsYnab) { YnabSheet(life: life) }
                }
            }
            .frame(height: 46)
            .padding(.horizontal, 16)
            Divider()
            Group {
                if let decision {
                    Sealed { decisionEditor(decision) }
                } else {
                    Sealed { baseEditor }
                }
            }
            .id(opened)
            .environment(\.highlightsTyped, true)
            .fixedSize(horizontal: false, vertical: true)
            .frame(minHeight: tallest, alignment: .topLeading)
            .padding(16)
            .frame(maxWidth: .infinity, alignment: .topLeading)
        }
        .background(RoundedRectangle(cornerRadius: 10).fill(color.opacity(0.08)))
        .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(color.opacity(0.3)))
    }

    private func written(_ value: Int?, _ unit: Unit) -> String {
        guard let value else { return "" }
        switch unit {
        case .age: return String(value)
        case .dollars: return value % 100 == 0 ? Format.dollars(value) : Format.money(value)
        case .percent: return String(format: "%.2f%%", Double(value) / 100)
        }
    }

    private func typed(_ entry: LifeValue?, _ unit: Unit) -> String {
        entry?.isTyped == true ? written(entry?.value, unit) : ""
    }

    private func fallback(_ entry: LifeValue?, _ unit: Unit) -> String {
        written(entry?.fallback ?? 0, unit)
    }

    private func typedAge(_ decision: Decision) -> String {
        decision.isFromAgeTyped ? written(decision.fromAge, .age) : ""
    }

    private func defaultAge(_ decision: Decision) -> String {
        decision.fromAgeFallback.map(String.init) ?? "now"
    }

    private func effect(_ decision: Decision, _ item: String) -> LifeValue? {
        decision.effects.first { $0.item == item }
    }

    private func drop(_ decision: Decision, _ items: [String]) {
        store.setLife("default", decision.name, items.map { ($0, "") })
    }

    private func change(_ decision: Decision, _ item: String, _ unit: Unit, width: CGFloat) -> some View {
        let entry = effect(decision, item)
        return EditCell(text: typed(entry, unit), prompt: fallback(entry, unit), width: width) { set(decision, item, $0) }
            .help(hint(entry, unit))
    }

    private var afterInflation: String {
        "\(plain((life.value("growth") ?? 0) - inflation)) after inflation"
    }

    private func priceTrend(_ decision: Decision) -> String {
        let growth = value(decision, "asset_growth") ?? inflation
        let rate = plain(inflation)
        if growth == inflation { return "Same as inflation, so it's still worth" }
        return growth < inflation ? "Everything else goes up \(rate), so it's only worth" : "Everything else goes up \(rate), so it's worth"
    }

    private func hint(_ entry: LifeValue?, _ unit: Unit) -> String {
        entry?.isTyped == true ? "Clear this to go back to the default, \(fallback(entry, unit))" : "This is the default. Type to change it"
    }

    private func target(_ item: String) -> String {
        item.hasPrefix("set:") || item.hasPrefix("add:") ? String(item.dropFirst(4)) : item
    }

    private func title(_ item: String) -> String {
        let name = target(item)
        switch name {
        case "pay": return "Take-home pay"
        case "retirement": return "401(k) plans"
        case "growth": return "Investment growth"
        case "one_off": return "One-off amount"
        case "asset_price": return "Home price today"
        case "asset_growth": return "Home price growth"
        default: return name.hasPrefix("expense:") ? String(name.dropFirst(8)) : name
        }
    }

    private func unit(_ item: String) -> Unit {
        ["growth", "asset_growth"].contains(target(item)) ? .percent : .dollars
    }

    private func isYearly(_ item: String) -> Bool {
        let name = target(item)
        return name == "pay" || name == "retirement" || name.hasPrefix("expense:")
    }

    private func perMonth(_ yearly: Int?) -> String {
        yearly.map { Format.dollars(Int((Double($0) / 12).rounded())) } ?? ""
    }

    private func perYear(_ cents: Int) -> String { Format.dollars(cents / 100 * 100) }

    private func monthly(_ entry: LifeValue?, width: CGFloat = 100, save: @escaping (String) -> Void) -> some View {
        EditCell(text: entry?.isTyped == true ? perMonth(entry?.value) : "", prompt: perMonth(entry?.fallback ?? 0), width: width) { entered in
            let digits = entered.filter { !"$, ".contains($0) }
            save(Double(digits).map { String(format: "%.2f", $0 * 12) } ?? entered)
        }
        .help(
            "\(Format.dollars(entry?.value ?? 0)) a year. "
                + (entry?.isTyped == true ? "Clear this to go back to the default, \(perMonth(entry?.fallback ?? 0)) a month" : "This is the default. Type to change it"))
    }

    private func yearly(_ entry: LifeValue?, save: @escaping (String) -> Void) -> some View {
        let whole = { (cents: Int) in Format.dollars(Int((Double(cents) / 100).rounded()) * 100) }
        return EditCell(text: entry?.isTyped == true ? whole(entry?.value ?? 0) : "", prompt: whole(entry?.fallback ?? 0), width: 88, save: save)
            .help(entry?.isTyped == true ? "Clear this to go back to the default, \(whole(entry?.fallback ?? 0)) a year" : "This is the default. Type to change it")
    }

    private func remove(_ title: String, _ action: @escaping () -> Void) -> some View {
        Button(action: action) { Image(systemName: "minus.circle") }
            .buttonStyle(.plain)
            .foregroundStyle(.tertiary)
            .help("Remove \(title)")
    }

    private func isPaidYearly(_ item: String) -> Bool { ["pay", "retirement"].contains(target(item)) }

    @ViewBuilder private func amounts(_ entry: LifeValue?, isYearly: Bool, save: @escaping (String) -> Void) -> some View {
        let cents = entry?.value ?? 0
        if isYearly {
            Text(perMonth(cents)).foregroundStyle(.secondary).padding(.trailing, 6)
            yearly(entry, save: save)
        } else {
            monthly(entry, width: 88, save: save)
            Text(perYear(cents)).foregroundStyle(.secondary).padding(.trailing, 6)
        }
    }

    private func baseMoney(_ item: String, isRemovable: Bool = false) -> some View {
        let save = { (value: String) in store.setLife("base", "", item, value) }
        return GridRow {
            Text(title(item)).lineLimit(1)
            amounts(life.entry(item), isYearly: isPaidYearly(item), save: save)
            if isRemovable { remove(title(item)) { store.setLife("default", "", item, "") } }
        }
    }

    private func savedLine(_ title: String, _ yearly: Int, isTotal: Bool = false) -> some View {
        GridRow {
            Text(title)
            Text(Format.dollars(yearly / 12)).padding(.trailing, 6)
            Text(Format.dollars(yearly / 100 * 100)).padding(.trailing, 6)
        }
        .fontWeight(isTotal ? .semibold : .regular)
        .foregroundStyle(yearly < 0 && title != "Total costs" ? Palette.critical : isTotal ? Palette.good : .primary)
    }

    private func baseField(_ name: String, _ item: String, _ unit: Unit, prompt: String? = nil, about: String) -> some View {
        let entry = life.entry(item)
        return GridRow {
            InfoLabel(title: name, detail: about)
            EditCell(text: typed(entry, unit), prompt: prompt ?? fallback(entry, unit), width: 104, isWholeNumber: unit == .age) {
                store.setLife("base", "", item, $0)
            }
            .help(prompt == nil ? hint(entry, unit) : "Clear this to go back to the default, \(prompt ?? "")")
        }
    }

    private var baseEditor: some View {
        let expenses = life.base.filter { $0.item.hasPrefix("expense:") }
        let left = (life.value("pay") ?? 0) - expenses.reduce(0) { $0 + $1.value }
        return HStack(alignment: .top, spacing: 24) {
            Grid(alignment: .trailing, horizontalSpacing: 12, verticalSpacing: 6) {
                GridRow {
                    InfoLabel(
                        title: "Total pay",
                        detail: "Everything you're paid in a year before tax, bonus included. Take-home pay and the 401(k) are worked out from it. "
                            + (life.pay.isGiven ? "" : "The grey figure is worked back from your take-home pay. ") + "\n\n" + breakdown(life.pay)
                    )
                    .gridColumnAlignment(.leading)
                    Text("")
                    EditCell(text: typed(life.entry("comp"), .dollars), prompt: fallback(life.entry("comp"), .dollars), width: 88) { total in
                        store.setLife("base", "", [("comp", total), ("pay", ""), ("retirement", "")])
                    }
                    .help("A year, before tax. Changing it resets take-home pay and the 401(k) to match")
                }
                GridRow {
                    Text("In today's dollars")
                    Text("A month").padding(.trailing, 6)
                    Text("A year").padding(.trailing, 6)
                }
                .font(.caption)
                .foregroundStyle(.secondary)
                baseMoney("pay")
                ForEach(expenses) { baseMoney($0.item, isRemovable: true) }
                GridRow {
                    EditCell(text: newExpense, prompt: "Add an expense", width: 150, alignment: .leading) { name in
                        if !name.isEmpty { store.setLife("base", "", "expense:\(name)", "") }
                    }
                }
                savedLine("Into investments", left)
                baseMoney("retirement")
                savedLine("Added to savings", left + (life.value("retirement") ?? 0), isTotal: true)
            }
            Grid(alignment: .trailing, horizontalSpacing: 16, verticalSpacing: 6) {
                GridRow {
                    InfoLabel(title: "Date of birth", detail: "Sets your age today. To try a different age, type one next to What I do now.").gridColumnAlignment(.leading)
                    birthday
                }
                baseField("Look ahead to age", "end_age", .age,
                    about: "The last age on the chart. It doesn't change your plan, only how much of it you see. The retirement answer always checks to 95 or later.")
                baseField("Starting amount", "start", .dollars, prompt: Format.dollars(life.today),
                    about: "What you have today. By default it follows your net worth in this app.")
                GridRow {
                    InfoLabel(
                        title: "Investments grow",
                        detail: "How much your investments grow in a typical year, before tax, with inflation included. Yours is \(afterInflation).\n\n"
                            + "Your mix suggests \(plain(life.mixGrowth)): \(life.stocksPercent)% in stocks at 7.5% a year, which is about what big banks forecast, and the other \(100 - life.stocksPercent)% at 4%. US stocks have done better than that in the past, closer to 10%, but no one can promise it again.\n\n"
                            + "This matters more than any other number here. One point less over 40 years can cut the result by a third.")
                    EditCell(text: typed(life.entry("growth"), .percent), prompt: fallback(life.entry("growth"), .percent), width: 104) {
                        store.setLife("base", "", "growth", $0)
                    }
                }
                GridRow {
                    HStack(spacing: 6) {
                        Spacer(minLength: 0)
                        Text(life.entry("growth")?.isTyped != true ? "From your mix, \(life.stocksPercent)% stocks" : "Your mix suggests")
                        if life.entry("growth")?.isTyped == true {
                            Button(plain(life.mixGrowth)) { store.setLife("base", "", "growth", "") }
                                .buttonStyle(.link)
                                .help("Use this instead. It follows your mix, \(life.stocksPercent)% stocks, as it changes")
                        }
                    }
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .frame(height: 16)
                    .gridCellColumns(2)
                }
                GridRow {
                    Button { showsDetails.toggle() } label: {
                        Label("Fine details", systemImage: showsDetails ? "chevron.down" : "chevron.right").contentShape(Rectangle())
                    }
                    .buttonStyle(.plain)
                    .foregroundStyle(.secondary)
                    .padding(.top, 6)
                    .help("Taxes, inflation and spending that creeps up. These already have sensible values")
                }
                if showsDetails {
                    GridRow {
                        InfoLabel(
                            title: "Inflation",
                            detail: "Pay, 401(k) and costs all rise by this much each year, so your pay keeps up with prices but never gets ahead. For a real raise, add a decision.\n\nEverything is shown in today's dollars, so this mostly matters for a mortgage, which gets easier to pay as prices rise.")
                        EditCell(text: typed(life.entry("raise"), .percent), prompt: fallback(life.entry("raise"), .percent), width: 104) {
                            store.setLife("base", "", "raise", $0)
                        }
                            .help(hint(life.entry("raise"), .percent))
                    }
                    baseField("I put into my 401(k)", "own_401k", .percent, about: ownShare)
                    baseField("Company adds", "match_401k", .percent, about: companyShare)
                    GridRow {
                        InfoLabel(title: "Taxes filed as", detail: "Married means one joint return, with the pay here as the only income. It applies to every job in the plan. To marry later, use Add a decision, then Get married.")
                        Picker(
                            "Taxes filed as",
                            selection: Binding(
                                get: { life.value("married") == 1 },
                                set: { store.setLife("base", "", "married", $0 ? "1" : "") })
                        ) {
                            Text("single").tag(false)
                            Text("married").tag(true)
                        }
                        .labelsHidden()
                        .frame(width: 104)
                    }
                    baseField("Spending creeps up", "creep", .percent,
                    about: "People tend to spend more as they earn more. While you're working, your costs rise this much a year on top of inflation. At 1%, a $1,000 cost becomes about $1,220 after 20 years. It stops for a cost once a decision sets it, since you've said what it will be. Type 0 for none.")
                }
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .monospacedDigit()
    }

    private func set(_ decision: Decision, _ item: String, _ value: String) {
        store.setLife("decision", decision.name, item, value)
    }

    private func add(_ decision: Decision, _ item: String, _ value: String) {
        set(decision, item, value)
    }

    private func addChange(_ decision: Decision) -> some View {
        let used = Set(decision.effects.map { target($0.item) })
        return Menu {
            ForEach(["pay", "retirement", "growth"].filter { !used.contains($0) }, id: \.self) { name in
                Button(name == "pay" ? "Pay" : title(name)) { add(decision, "set:\(name)", "") }
            }
            Divider()
            Button("Something new each month…") {
                newExpense = ""
                isNaming = .expense
            }
            if value(decision, "add:pay") == nil {
                Button("Extra income each month") { add(decision, "add:pay", "") }
            }
            if !used.contains("spending") {
                Button("Spending less overall") { add(decision, "spending", "") }
            }
            if used.contains("asset_price"), !used.contains("asset_help") {
                Button("Help from family") { add(decision, "asset_help", "") }
            }
            if !used.contains("leave"), effect(decision, "set:pay") != nil {
                Button("Money to leave behind") { add(decision, "leave", "") }
            }
            if decision.kind == "Have kids", LifeScreen.kidItems.contains(where: { !used.contains($0) }) {
                Button("Daycare, school and college") {
                    for item in LifeScreen.kidItems where !used.contains(item) { add(decision, item, "") }
                }
            }
            if !used.contains("health_until_65") {
                Button("Health insurance until 65") { add(decision, "health_until_65", "") }
            }
            if !used.contains("market_drop") {
                Button("A fall in the market") { add(decision, "market_drop", "") }
            }
            if !used.contains("one_off") {
                Button("Receive money once") { add(decision, "one_off", "100000") }
                Button("Pay for something once") { add(decision, "one_off", "-25000") }
            }
            if !used.contains("asset_price") {
                Button("Buying a home") {
                    for item in ["asset_price", "asset_growth", "asset_down", "asset_rate"] {
                        add(decision, item, "")
                    }
                }
            }
        } label: {
            Label("Add a change", systemImage: "plus")
        }
        .fixedSize()
        .help("Choose something else this decision changes")
    }

    private func value(_ decision: Decision, _ item: String) -> Int? {
        decision.effects.first { $0.item == item }?.value
    }

    private func payment(_ borrowed: Double, _ yearlyRate: Double) -> Double {
        let rate = yearlyRate / 12
        return rate == 0 ? borrowed / 360 : borrowed * rate / (1 - pow(1 + rate, -360))
    }

    private func home(_ decision: Decision) -> some View {
        let price = value(decision, "asset_price") ?? 0
        let down = value(decision, "asset_down") ?? 10_000
        let hasMortgage = value(decision, "asset_down") != nil
        let pace = (1 + Double(value(decision, "asset_growth") ?? 0) / 10_000) / (1 + Double(inflation) / 10_000)
        let then = Double(price) * pow(pace, Double(start(decision) - (life.currentAge ?? 0)))
        let atEnd = Double(price) * pow(pace, Double(life.lastsTo - (life.currentAge ?? 0)))
        let tag = then * pow(1 + Double(inflation) / 10_000, Double(start(decision) - (life.currentAge ?? 0)))
        let help = Double(max(value(decision, "asset_help") ?? 0, 0))
        let due = then * Double(down) / 10_000
        let upFront = max(due - help, 0)
        let each = payment(max(then - due - max(help - due, 0), 0), Double(value(decision, "asset_rate") ?? 0) / 10_000)
        return VStack(alignment: .leading, spacing: 10) {
            HStack(spacing: 8) {
                Text("Buy a home for")
                change(decision, "asset_price", .dollars, width: 120)
                Text("in today's dollars").foregroundStyle(.secondary)
                remove("the home") {
                    drop(decision, ["asset_price", "asset_growth", "asset_down", "asset_rate", "asset_help"])
                }
            }
            HStack(spacing: 8) {
                Text("Pay")
                Picker(
                    "Pay",
                    selection: Binding(
                        get: { hasMortgage },
                        set: { mortgage in
                            guard mortgage != hasMortgage else { return }
                            if mortgage {
                                set(decision, "asset_down", "")
                                set(decision, "asset_rate", "")
                            } else {
                                drop(decision, ["asset_down", "asset_rate"])
                            }
                        })
                ) {
                    Text("with a mortgage").tag(true)
                    Text("all in cash").tag(false)
                }
                .labelsHidden()
                .fixedSize()
                if hasMortgage {
                    change(decision, "asset_down", .percent, width: 74)
                    Text("down, at")
                    change(decision, "asset_rate", .percent, width: 70)
                    Text("for 30 years")
                }
            }
            if value(decision, "asset_growth") != nil {
                HStack(spacing: 8) {
                    Text("Its price goes up")
                    change(decision, "asset_growth", .percent, width: 74)
                    Text("a year")
                    Text(priceTrend(decision) + " \(short(Int(atEnd))) in today's dollars at \(life.lastsTo)").foregroundStyle(.secondary)
                }
            }
            if value(decision, "asset_help") != nil {
                HStack(spacing: 8) {
                    InfoLabel(
                        title: "Family gives",
                        detail: "Money from parents or anyone else toward the home. It pays the down payment first, and anything over that makes the mortgage smaller.\n\nThis treats it as a gift, not a loan, so you don't pay it back.")
                    change(decision, "asset_help", .dollars, width: 120)
                    Text("toward it")
                    remove("this help") { drop(decision, ["asset_help"]) }
                }
            }
            Text(
                "At \(start(decision)) the price tag would say \(short(Int(tag))), which is \(short(Int(then))) in today's dollars.\n" + (hasMortgage
                    ? "\(short(Int(upFront))) up front, then about \(Format.dollars(Int(each))) a month, both in today's dollars and already counted."
                    : "\(short(Int(upFront))) in today's dollars comes out of your savings.")
            )
            .foregroundStyle(.secondary)
        }
    }

    private func oneOff(_ decision: Decision, _ amount: Int) -> some View {
        let isWindfall = amount > 0 || (amount == 0 && gives.contains(decision.name))
        return HStack(spacing: 8) {
            Picker(
                "Once",
                selection: Binding(
                    get: { isWindfall },
                    set: { windfall in
                        if windfall { gives.insert(decision.name) } else { gives.remove(decision.name) }
                        if amount != 0 { set(decision, "one_off", written(windfall ? abs(amount) : -abs(amount), .dollars)) }
                    })
            ) {
                Text("I pay").tag(false)
                Text("I get").tag(true)
            }
            .labelsHidden()
            .fixedSize()
            EditCell(
                text: effect(decision, "one_off")?.isTyped == true ? written(abs(amount), .dollars) : "",
                prompt: written(abs(effect(decision, "one_off")?.fallback ?? 0), .dollars), width: 120
            ) { entered in
                let plain = entered.filter { !"-$, ".contains($0) }
                set(decision, "one_off", plain.isEmpty ? "" : (isWindfall ? "" : "-") + plain)
            }
            Text("once")
            Text("in today's dollars").foregroundStyle(.secondary)
            remove("the one-time amount") { drop(decision, ["one_off"]) }
        }
    }

    private var ownShare: String {
        let limit = 2_450_000
        let room = limit - life.pay.own
        return "The most you can put in is \(Format.dollars(limit)) a year (2026, under age 50). The plan stops there, even if your percentage comes to more.\n\n"
            + "At \(plain(life.value("own_401k") ?? 0)) of your total pay, you put in \(Format.dollars(life.pay.own)) a year. "
            + (room > 0 ? "You could add \(Format.dollars(room)) more." : "That's the limit.")
    }

    private var companyShare: String {
        "What your company puts in on top. It doesn't count toward your own limit, and it isn't part of your take-home pay.\n\n"
            + "At \(plain(life.value("match_401k") ?? 0)) of your total pay, that's \(Format.dollars(life.pay.match)) a year. Only your first $360,000 of pay can be matched."
    }

    private func breakdown(_ pay: Pay) -> String {
        let kept = pay.total > 0 ? Int((Double(pay.takeHome) / Double(pay.total) * 100).rounded()) : 0
        return "Of \(Format.dollars(pay.total)): federal tax \(Format.dollars(pay.federal)), state \(Format.dollars(pay.state)), city \(Format.dollars(pay.city)), "
            + "Social Security, Medicare and state insurance \(Format.dollars(pay.payroll)), and your Roth 401(k) \(Format.dollars(pay.own)). "
            + "That leaves \(Format.dollars(pay.takeHome)) a year, or \(kept)%."
    }

    private func totalLine(_ decision: Decision) -> some View {
        let comp = effect(decision, "comp")
        return GridRow {
            InfoLabel(title: "Total pay", detail: "Before tax, bonus included." + (decision.pay.map { "\n\n" + breakdown($0) } ?? ""))
                .gridColumnAlignment(.leading)
            Text("")
            Text("")
            Text("")
            EditCell(text: typed(comp, .dollars), prompt: fallback(comp, .dollars), width: 88) { total in
                store.setLife("decision", decision.name, [("comp", total), ("set:pay", ""), ("set:retirement", "")])
            }
            .help("A year, before tax, bonus included. Changing it resets take-home pay and the 401(k) to match")
            Text("before tax, in today's dollars. It was \(written(comp?.before ?? life.value("comp"), .dollars))").foregroundStyle(.secondary).gridColumnAlignment(.leading)
            Text("")
        }
    }

    private var lineHeadings: some View {
        GridRow {
            Text("In today's dollars")
            Text("Before").help("What it is the year before this starts, with everything earlier in your plan")
            Text("")
            Text("A month").padding(.trailing, 6)
            Text("A year").padding(.trailing, 6)
            Text("")
            Text("")
        }
        .font(.caption)
        .foregroundStyle(.secondary)
    }

    private func changeLine(_ decision: Decision, _ effect: LifeValue) -> some View {
        let name = target(effect.item)
        let isAdded = effect.item.hasPrefix("add:")
        let now = effect.before ?? life.value(name) ?? 0
        let isSame = !isAdded && abs(effect.value - now) < 1200
        let save = { (value: String) in set(decision, effect.item, value) }
        return GridRow {
            Text(isAdded && name == "pay" ? "Extra income, after tax" : decision.kind == "Retire / FI" && name == "pay" ? "Pay from work" : title(effect.item)).lineLimit(1).gridColumnAlignment(.leading)
            Text(isSame || isAdded && (now == 0 || name == "pay") ? "" : isYearly(name) ? perMonth(now) : written(now, unit(name))).foregroundStyle(.secondary)
            Image(systemName: isAdded ? "plus" : "arrow.right").foregroundStyle(.secondary).opacity(isSame ? 0 : 1)
                .help(isAdded ? "Added on top of whatever it is at that point" : "Replaces what it was")
            if isYearly(name) {
                amounts(effect, isYearly: isPaidYearly(effect.item), save: save)
            } else if unit(name) == .percent {
                Text("")
                change(decision, effect.item, .percent, width: 88)
            } else {
                Text("")
                change(decision, effect.item, .dollars, width: 88)
            }
            Text(unit(name) == .percent ? "inflation included" : "")
                .foregroundStyle(.secondary)
                .gridColumnAlignment(.leading)
            remove(title(effect.item)) { drop(decision, [effect.item]) }
        }
    }

    private func hasUsual(_ decision: Decision, _ item: String) -> Bool {
        ["Get married", "Have kids", "Retire / FI"].contains(decision.kind)
            || item == LifeScreen.rent && (decision.kind == "Pay more rent" || value(decision, "asset_price") != nil)
    }

    private func isOwned(_ decision: Decision) -> Bool {
        life.decisions.contains {
            $0.isOn && $0.name != decision.name && (value($0, "asset_price") ?? 0) > 0 && start($0) <= start(decision) && endAge($0) == nil
        }
    }

    private func saveCost(_ decision: Decision, _ item: String, _ entered: String) {
        let digits = entered.filter { !"$, ".contains($0) }
        if entered.isEmpty, !hasUsual(decision, item) {
            if effect(decision, item) != nil { drop(decision, [item]) }
        } else {
            set(decision, item, Double(digits).map { String(format: "%.2f", $0 * 12) } ?? entered)
        }
    }

    private func costNote(_ decision: Decision, _ item: String) -> String {
        if item == LifeScreen.rent, value(decision, "asset_price") == nil {
            let bought = life.decisions.filter { $0.isOn && (value($0, "asset_price") ?? 0) > 0 }.map(start).min()
            if let bought, bought > start(decision), endAge(decision).map({ bought < $0 }) ?? true { return "until you buy at \(bought)" }
        }
        if decision.kind == "Retire / FI" {
            let grown = life.decisions.filter { $0.isOn && $0.kind == "Have kids" && effect($0, item) != nil }.compactMap(endAge).max()
            if let grown, grown > start(decision) { return "from \(grown), after the kids" }
        }
        return ""
    }

    private func isHomeCost(_ line: BudgetLine?) -> Bool {
        guard let line, "set:" + line.item == LifeScreen.rent else { return false }
        return life.decisions.contains { $0.name == line.source && value($0, "asset_price") != nil }
    }

    private func costRow(_ item: String, _ stage: Stage, _ old: Stage?, _ decision: Decision?) -> BudgetRow {
        let line = stage.budget.first { $0.item == item }
        let past = old?.budget.first { $0.item == item }
        let name = item.hasPrefix("expense:") && isHomeCost(line) ? "Home taxes and fees" : StageTable.name(item)
        let isDrift = (item.hasPrefix("expense:") || item == "mortgage") && line != nil && past?.source == line?.source
        var row = BudgetRow(
            id: item, title: name, before: old == nil ? nil : past?.amount ?? 0, now: line?.amount ?? 0, source: line?.source ?? "", isDrift: isDrift)
        let set = "set:" + item
        guard item.hasPrefix("expense:") else { return row }
        if let decision {
            row.source = ""
            if set == LifeScreen.rent, isOwned(decision) {
                row.note = "you own"
            } else if let effect = effect(decision, set) {
                row.now = effect.value
                row.before = effect.before
                row.isDrift = false
                row.note = costNote(decision, set)
                row.entry = effect
                row.save = { saveCost(decision, set, $0) }
            } else {
                row.entry = LifeValue(item: set, value: row.now, fallback: row.now, isTyped: false, before: nil)
                row.save = { if !$0.isEmpty { saveCost(decision, set, $0) } }
            }
        } else if let owner = life.decisions.first(where: { $0.name == line?.source }), let effect = effect(owner, set), abs(effect.value - row.now) < 1200 {
            row.entry = effect
            row.save = { saveCost(owner, set, $0) }
        } else if old == nil, let entry = life.entry(item) {
            row.entry = entry
            row.save = { store.setLife("base", "", item, Double($0.filter { !"$, ".contains($0) }).map { String(format: "%.2f", $0 * 12) } ?? $0) }
        }
        return row
    }

    private func incomeRows(_ stage: Stage, _ old: Stage?) -> [BudgetRow] {
        let all = stage.income + (old?.income ?? [])
        let order = ["pay", "partner_pay", "tax_saved", "benefit", "partner_benefit", "extra"]
        return order.flatMap { item in
            let sources = item == "extra" ? Array(Set(all.filter { $0.item == item }.map(\.source))).sorted() : [""]
            return sources.compactMap { source -> BudgetRow? in
                let matches = { (line: BudgetLine) in line.item == item && (item != "extra" || line.source == source) }
                let now = stage.income.first(where: matches)
                let past = old?.income.first(where: matches)
                guard now != nil || past != nil else { return nil }
                let names = [
                    "pay": "Your job", "partner_pay": "Partner's job", "benefit": "Your Social Security",
                    "partner_benefit": "Partner's Social Security",
                    "tax_saved": (now ?? past)!.amount < 0 ? "Extra tax, filing together" : "Tax saved, filing together",
                ]
                return BudgetRow(
                    id: item + source, title: names[item] ?? source, before: old == nil ? nil : past?.amount ?? 0, now: now?.amount ?? 0,
                    source: item == "tax_saved" ? "" : now?.source ?? "", isIncome: true)
            }
        }
    }

    private func budgetTable(_ stage: Stage, _ old: Stage?, _ decision: Decision? = nil) -> some View {
        let base = life.base.map(\.item).filter { $0.hasPrefix("expense:") }
        let added = decision?.effects.map(\.item).filter { $0.hasPrefix("set:expense:") }.map(target) ?? []
        let listed = (stage.budget + (old?.budget ?? [])).map(\.item)
        var items: [String] = []
        for item in base + added + listed where !items.contains(item) { items.append(item) }
        let costs = items.map { costRow($0, stage, old, decision) }.filter { decision != nil && $0.save != nil || $0.now != 0 || ($0.before ?? 0) != 0 }
        return BudgetTable(
            stage: stage, old: old, income: incomeRows(stage, old), costs: costs, creep: life.value("creep") ?? 0,
            showsTotals: decision?.isOn ?? true, open: { opened = $0 })
    }

    @ViewBuilder private func budget(_ decision: Decision) -> some View {
        let age = start(decision)
        if let stage = life.stages.first(where: { $0.firstAge <= age && age <= $0.lastAge }) {
            VStack(alignment: .leading, spacing: 10) {
                Button { showsBudget.toggle() } label: {
                    HStack(spacing: 6) {
                        Image(systemName: showsBudget ? "chevron.down" : "chevron.right").foregroundStyle(.secondary).frame(width: 12)
                        Text("Budget at \(age), in today's dollars").fontWeight(.semibold)
                        if decision.isOn {
                            Text("Spend \(perMonth(stage.spent)) a month,").foregroundStyle(.secondary)
                            Text(stage.saved < 0 ? "take \(perYear(-stage.saved)) a year from savings" : "save \(perYear(stage.saved)) a year")
                                .foregroundStyle(stage.saved < 0 ? Palette.critical : Palette.good)
                        }
                    }
                    .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .help("Every cost from this age on. Change any of them here; the rest carry on from before")
                if showsBudget {
                    budgetTable(stage, life.stages.first { $0.firstAge <= age - 1 && age - 1 <= $0.lastAge }, decision)
                }
            }
        }
    }

    private func plain(_ percent: Int) -> String {
        String(format: "%g%%", Double(percent) / 100)
    }

    private var fall: String { plain(life.value("crash") ?? life.mixCrash) }

    private func drop(_ decision: Decision, _ percent: Int) -> some View {
        HStack(spacing: 8) {
            Text("Everything invested falls")
            change(decision, "market_drop", .percent, width: 74)
            Text("once, at \(start(decision))")
            remove("the fall") { drop(decision, ["market_drop"]) }
        }
    }

    private func spending(_ decision: Decision) -> some View {
        HStack(spacing: 8) {
            Text("I'll spend")
            change(decision, "spending", .percent, width: 74)
            Text("of what I spend then, on everything else")
            remove("this") { drop(decision, ["spending"]) }
        }
        .help("Applies to every cost except a mortgage, health insurance and any cost listed here. Set any of them yourself under Budget")
    }

    private func health(_ decision: Decision) -> some View {
        HStack(spacing: 8) {
            Text("Health insurance")
            monthly(effect(decision, "health_until_65")) { set(decision, "health_until_65", $0) }
            Text("a month in today's dollars until 65, when Medicare starts")
            remove("health insurance") { drop(decision, ["health_until_65"]) }
        }
    }

    private func kids(_ decision: Decision) -> some View {
        let from = start(decision)
        return VStack(alignment: .leading, spacing: 7) {
            HStack(spacing: 8) {
                Text("Cost per kid, in today's dollars").fontWeight(.semibold)
                Text("(two kids, born two years apart)").foregroundStyle(.secondary)
            }
            Grid(alignment: .leading, horizontalSpacing: 12, verticalSpacing: 7) {
                if let daycare = effect(decision, "kids_daycare") {
                    kidLine(decision, daycare, "Daycare", "until each is 4", "you're \(from) to \(from + 5)")
                }
                if let tuition = effect(decision, "kids_tuition") {
                    kidLine(decision, tuition, "School", "from 4 to 17", "you're \(from + 4) to \(from + 19)", LifeScreen.schools)
                }
                if let school = effect(decision, "kids_school") {
                    kidLine(decision, school, "After-school and camps", "from 4 to 17", "you're \(from + 4) to \(from + 19)")
                }
                if let college = effect(decision, "kids_college") {
                    kidLine(decision, college, "College", "for four years, from 18", "you're \(from + 18) to \(from + 23)", LifeScreen.colleges)
                }
            }
        }
    }

    private func kidLine(
        _ decision: Decision, _ entry: LifeValue, _ name: String, _ when: String, _ ages: String, _ kinds: [(String, Int)] = []
    ) -> some View {
        GridRow {
            Text(name)
            if kinds.isEmpty {
                monthly(entry) { set(decision, entry.item, $0) }
                Text("a month")
            } else {
                change(decision, entry.item, .dollars, width: 100)
                Text("a year")
            }
            if kinds.isEmpty {
                Text(when).foregroundStyle(.secondary)
            } else {
                kindPicker(decision, entry, name, kinds)
            }
            Text(ages).foregroundStyle(.secondary)
            remove(name.lowercased()) { drop(decision, [entry.item]) }
        }
    }

    private func kindPicker(_ decision: Decision, _ entry: LifeValue, _ name: String, _ kinds: [(String, Int)]) -> some View {
        let known = kinds.first { $0.1 * 100 == entry.value }?.1
        return Picker(
            name,
            selection: Binding(
                get: { known ?? LifeScreen.ownAmount },
                set: { cost in
                    guard cost != LifeScreen.ownAmount, cost != known else { return }
                    set(decision, entry.item, cost * 100 == entry.fallback ? "" : String(cost))
                })
        ) {
            ForEach(kinds, id: \.1) { kind in Text(kind.0).tag(kind.1) }
            if known == nil { Text("My own amount").tag(LifeScreen.ownAmount) }
        }
        .labelsHidden()
        .frame(width: 170, height: 22)
        .help("Fills in a typical yearly cost for each kid. Type over it for a school you have in mind")
    }

    private func benefit(_ decision: Decision) -> some View {
        let isMarried = life.decisions.contains { $0.isOn && $0.partner != nil }
        let cut = Double(value(decision, "benefit_cut") ?? 0) / 10_000
        let parts = [effect(decision, "add:pay"), isMarried ? effect(decision, "partner_benefit") : nil].compactMap { $0 }
        let total = parts.reduce(0) { $0 + $1.value }
        return VStack(alignment: .leading, spacing: 12) {
            Grid(alignment: .leading, horizontalSpacing: 12, verticalSpacing: 7) {
                if effect(decision, "benefit_cut") != nil {
                    GridRow {
                        Text("Benefits are cut by")
                        change(decision, "benefit_cut", .percent, width: 100)
                        Text("of what today's rules promise").foregroundStyle(.secondary)
                    }
                }
                if let own = effect(decision, "add:pay") {
                    GridRow {
                        Text("You get")
                        monthly(own) { set(decision, "add:pay", $0) }
                        Text(own.isTyped ? "a month in today's dollars, your own amount" : "a month in today's dollars, after the cut").foregroundStyle(.secondary)
                    }
                }
                if isMarried, let theirs = effect(decision, "partner_benefit") {
                    GridRow {
                        Text("Your partner gets")
                        monthly(theirs) { set(decision, "partner_benefit", $0) }
                        Text(theirs.isTyped ? "a month in today's dollars, your own amount" : "a month in today's dollars, after the cut").foregroundStyle(.secondary)
                    }
                }
            }
            if cut > 0, cut < 1, parts.allSatisfy({ !$0.isTyped }) {
                Text("Without a cut, that \(Format.dollars(total / 12)) a month would be \(Format.dollars(Int(Double(total) / (1 - cut)) / 12)), both in today's dollars.")
                    .foregroundStyle(.secondary)
            }
        }
    }

    private func partner(_ decision: Decision) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            Grid(alignment: .leading, horizontalSpacing: 12, verticalSpacing: 7) {
                GridRow {
                    Text("Partner's total pay")
                    change(decision, value(decision, "partner_comp") != nil ? "partner_comp" : "partner_pay", .dollars, width: 100)
                    Text("a year before tax, in today's dollars").foregroundStyle(.secondary)
                }
                if value(decision, "partner_until") != nil {
                    GridRow {
                        Text("They stop working when you're")
                        change(decision, "partner_until", .age, width: 100)
                        Text("whatever you're doing then").foregroundStyle(.secondary)
                    }
                }
                if value(decision, "partner_comp") != nil {
                    GridRow {
                        InfoLabel(
                            title: "They bring",
                            detail: "What they'll have saved and invested by the wedding, less anything they owe. It joins your savings that year and grows with them.\n\nThis treats it all as regular investments. If a lot of it is in a 401(k) or IRA, you'd get a bit less of it, since taking it out is taxed.")
                        EditCell(
                            text: typed(effect(decision, "partner_savings"), .dollars),
                            prompt: written(effect(decision, "partner_savings")?.fallback ?? 0, .dollars), width: 100
                        ) { set(decision, "partner_savings", $0) }
                        Text("once, at \(start(decision)), in today's dollars").foregroundStyle(.secondary)
                    }
                }
                if let costs = effect(decision, "partner_costs"), costs.value != 0 {
                    GridRow {
                        Text("Adds to our spending")
                        monthly(costs) { set(decision, "partner_costs", $0) }
                        Text("a month for life, in today's dollars").foregroundStyle(.secondary)
                        remove("this") { drop(decision, ["partner_costs"]) }
                    }
                }
            }
            if let adds = decision.partner { partnerAdds(adds, costs: value(decision, "partner_costs") ?? 0, until: value(decision, "partner_until")) }
        }
    }

    private func partnerAdds(_ adds: Partner, costs: Int, until: Int?) -> some View {
        let detail = "Filing taxes together usually costs less than filing apart, most of all when one of you earns much more. The budget below lists it on its own line."
            + (costs > 0 ? "\n\nTheir \(perMonth(costs)) a month of added spending is in the budget too." : "")
            + (adds.saved > 0 ? "\n\nAnother \(perYear(adds.saved)) a year goes into their 401(k)." : "")
            + "\n\nYou have two incomes" + (until.map { " until \($0)" } ?? "") + " and one budget. Each income starts and stops on its own."
        let tax = adds.taxSaved == 0 ? "" : adds.taxSaved > 0
            ? ", plus \(perYear(adds.taxSaved)) saved by filing together" : ", less \(perYear(-adds.taxSaved)) of extra tax from filing together"
        return InfoLabel(title: "Takes home \(perYear(adds.takeHome - adds.taxSaved)) a year" + tax + ", in today's dollars", detail: detail)
            .fontWeight(.semibold)
    }

    private func leaving(_ decision: Decision) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(spacing: 8) {
                InfoLabel(
                    title: "Leave behind",
                    detail: "What you want left at \(life.lastsTo). The ages at the top are the first that leave at least this much, counting any home you own. It doesn't change the chart.\n\n"
                        + "To give money while you're alive, use Add a decision, then One-time money.")
                change(decision, "leave", .dollars, width: 104)
                Text("at \(life.lastsTo), in today's dollars")
                remove("this") { drop(decision, ["leave"]) }
            }
            if decision.isOn { legacy(value(decision, "leave") ?? 0) }
        }
    }

    private func legacy(_ wanted: Int) -> some View {
        let left = life.leftBehind
        let home = life.leftInHome ?? 0
        let isEnough = left.map { $0 >= wanted } ?? false
        let parts = left.map { short($0 - home) + (home > 0 ? " plus a home worth \(short(home))" : "") + " in today's dollars" } ?? ""
        let text: String
        if let left {
            text = isEnough
                ? "You'd leave \(parts)" + (wanted > 0 ? ". That's \(short(left - wanted)) more than you want." : ".")
                : "You'd leave \(parts). That's \(short(wanted - left)) too little. The ages at the top show when to retire instead."
        } else {
            let age = life.steps.last?.runsOut
            text = "Your money runs out \(age.map { "at \($0)" } ?? "before \(life.lastsTo)"), so there would be none to leave. The ages at the top show when to retire instead."
        }
        return Text(text)
            .font(.callout)
            .foregroundStyle(isEnough ? Color.secondary : Palette.critical)
            .fixedSize(horizontal: false, vertical: true)
    }

    private func ownedFrom(_ decision: Decision) -> Int? {
        life.decisions.filter { $0.isOn && $0.name != decision.name && (value($0, "asset_price") ?? 0) > 0 }.map(start).min()
    }

    private func decisionEditor(_ decision: Decision) -> some View {
        let isBenefit = decision.kind == "Social Security"
        let lines = decision.effects.filter { target($0.item) != $0.item && !(isBenefit && $0.item == "add:pay") }
        let shown = lines.filter { line in
            !line.item.hasPrefix("set:expense:") && !(line.item == "set:retirement" && line.value == 0 && !line.isTyped)
        }
        return VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 8) {
                timing(decision)
                Spacer(minLength: 0)
                if !decision.about.isEmpty { InfoLabel(title: "Defaults", detail: decision.about).font(.callout).foregroundStyle(.secondary) }
            }
            if !decision.warning.isEmpty { alert(decision.warning) }
            if value(decision, "asset_price") != nil { home(decision) }
            if let percent = value(decision, "market_drop") { drop(decision, percent) }
            if let amount = value(decision, "one_off") { oneOff(decision, amount) }
            if partnerPay(decision) != nil { partner(decision) }
            if isBenefit { benefit(decision) }
            if decision.effects.contains(where: { $0.item.hasPrefix("kids_") }) { kids(decision) }
            if !shown.isEmpty || decision.pay != nil {
                Grid(alignment: .trailing, horizontalSpacing: 12, verticalSpacing: 7) {
                    lineHeadings
                    if decision.pay != nil { totalLine(decision) }
                    ForEach(shown) { effect in
                        changeLine(decision, effect)
                    }
                }
            }
            if value(decision, "spending") != nil { spending(decision) }
            if let health = effect(decision, "health_until_65"), health.isTyped || start(decision) < 65 { self.health(decision) }
            if value(decision, "leave") != nil { leaving(decision) }
            budget(decision)
            if decision.effects.isEmpty {
                Text("Nothing changes yet. Add what this decision changes.").foregroundStyle(.secondary)
            }
        }
        .monospacedDigit()
    }

    private func ending(_ decision: Decision) -> Ending {
        if !decision.untilDecision.isEmpty { return .decision(decision.untilDecision) }
        return decision.untilAge == nil ? .good : decision.forYears == nil ? .age : .years
    }

    private func endAge(_ decision: Decision) -> Int? {
        guard !decision.untilDecision.isEmpty else { return decision.untilAge }
        return life.decisions.first { $0.name == decision.untilDecision && $0.isOn }.map(start)
    }

    private func untilTitle(_ other: Decision) -> String {
        other.kind == "Retire / FI" ? "until I retire" : "until “\(other.name)” starts"
    }

    private func timing(_ decision: Decision) -> some View {
        let isOnce = isOnce(decision)
        let isMarriage = value(decision, "partner_comp") != nil
        return HStack(spacing: 8) {
            Text(isOnce ? "Happens at" : "Starts at")
            EditCell(text: typedAge(decision), prompt: defaultAge(decision), width: 48, isWholeNumber: true) {
                move(decision, to: $0)
            }
            .help("The age this happens. The same as the age in the list")
            if decision.isJob, decision.kind != "Retire / FI" {
                let next = life.decisions.first { $0.name == decision.untilDecision }
                Text(
                    next.map { $0.kind == "Retire / FI" ? "and lasts until you retire at \(start($0))" : "and lasts until “\($0.name)” at \(start($0))" }
                        ?? "and lasts until your next job or retiring")
                    .help("You have one job at a time, so this ends when the next one starts")
            } else if !isOnce, value(decision, "partner_pay") == nil, !isMarriage || ending(decision) != .good {
                Text(isMarriage ? "and the marriage lasts" : "and lasts")
                Picker(
                    "Lasts",
                    selection: Binding(
                        get: { ending(decision) },
                        set: { chosen in
                            guard chosen != ending(decision) else { return }
                            switch chosen {
                            case .good:
                                set(decision, decision.forYears != nil ? "for_years" : decision.untilAge != nil ? "until_age" : "until_decision", "")
                            case .years: set(decision, "for_years", String(max((endAge(decision) ?? start(decision) + 5) - start(decision), 1)))
                            case .age: set(decision, "until_age", String(endAge(decision) ?? start(decision) + 5))
                            case .decision(let name): set(decision, "until_decision", name)
                            }
                        })
                ) {
                    Text("for good").tag(Ending.good)
                    Text("for some years").tag(Ending.years)
                    Text("until age").tag(Ending.age)
                    Divider()
                    ForEach(life.decisions.filter { $0.name != decision.name }) { other in
                        Text(untilTitle(other)).tag(Ending.decision(other.name))
                    }
                }
                .labelsHidden()
                .fixedSize()
                .help(
                    value(decision, "asset_price") == nil
                        ? "Whether these changes stay, stop at some age, or stop when another decision starts"
                        : "When the monthly changes stop. The home and its mortgage stay either way")
                if let other = life.decisions.first(where: { $0.name == decision.untilDecision }) {
                    Text(
                        !other.isOn
                            ? "which is off, so for good"
                            : start(other) > start(decision) ? "at \(start(other))" : "at \(start(other)), so it never starts"
                    )
                    .foregroundStyle(other.isOn && start(other) <= start(decision) ? Palette.critical : .secondary)
                }
                if let years = decision.forYears {
                    EditCell(text: String(years), width: 48, isWholeNumber: true) { entered in
                        guard let count = Int(entered) else { return }
                        set(decision, "for_years", String(max(count, 1)))
                    }
                    .help("The end moves along when you change the starting age")
                    Text("years, until \(start(decision) + years)").foregroundStyle(.secondary)
                } else if let until = decision.untilAge {
                    EditCell(text: String(until), width: 48, isWholeNumber: true) { entered in
                        guard let age = Int(entered) else { return }
                        set(decision, "until_age", String(max(age, start(decision) + 1)))
                    }
                }
            }
        }
        .frame(height: 24)
    }

    private func controls(_ decision: Decision) -> some View {
        HStack(spacing: 14) {
            addChange(decision)
            Menu {
                Button("Rename…") {
                    newExpense = decision.name
                    isNaming = .decision
                }
                Button("Delete", role: .destructive) { isDeleting = true }
            } label: {
                Image(systemName: "ellipsis")
            }
            .menuIndicator(.hidden)
            .fixedSize()
            .help("Rename or delete this decision")
        }
        .monospacedDigit()
        .confirmationDialog("Delete “\(decision.name)”?", isPresented: $isDeleting) {
            Button("Delete", role: .destructive) {
                store.deleteDecision(decision.name)
                opened = LifeScreen.today
            }
        }
        .alert(
            isNaming == .decision ? "Rename this decision" : "What is the new monthly cost?",
            isPresented: Binding(get: { isNaming != nil }, set: { if !$0 { isNaming = nil } }), presenting: isNaming
        ) { naming in
            TextField("Name", text: $newExpense)
            Button("Cancel", role: .cancel) { newExpense = "" }
            Button(naming == .decision ? "Rename" : "Add") {
                let name = newExpense.trimmingCharacters(in: .whitespaces)
                newExpense = ""
                guard !name.isEmpty else { return }
                if naming == .expense {
                    add(decision, "add:expense:\(name)", "")
                } else if name != decision.name, store.renameDecision(decision.name, to: name) {
                    opened = name
                }
            }
        }
    }

    private static let isoDay: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "yyyy-MM-dd"
        formatter.locale = Locale(identifier: "en_US_POSIX")
        return formatter
    }()

    private var birthday: some View {
        let known = LifeScreen.isoDay.date(from: life.birthDate)
        return Button(known?.formatted(date: .abbreviated, time: .omitted) ?? "Add…") {
            birth = known ?? Calendar.current.date(byAdding: .year, value: -(life.currentAge ?? 25), to: Date()) ?? Date()
            isAskingBirth = true
        }
        .help("Sets your current age. It stays on this Mac")
        .popover(isPresented: $isAskingBirth) {
            VStack(alignment: .leading, spacing: 12) {
                Text("Date of birth").font(.headline)
                DatePicker("Date of birth", selection: $birth, in: ...Date(), displayedComponents: .date)
                    .datePickerStyle(.field)
                    .labelsHidden()
                HStack {
                    Button("Cancel") { isAskingBirth = false }
                    Button("Save") {
                        store.setBirthDate(LifeScreen.isoDay.string(from: birth))
                        isAskingBirth = false
                    }
                    .keyboardShortcut(.defaultAction)
                }
            }
            .padding(16)
        }
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 20) {
                if life.steps.isEmpty {
                    Text("Add your date of birth under “What I do now” to see where you end up.").font(.title3)
                } else {
                    answer
                }
                Sealed { settings }
                if !life.steps.isEmpty {
                    HStack(alignment: .firstTextBaseline) {
                        if let gap = life.shortfall {
                            alert(
                                "You'd spend more than you take home "
                                    + (gap.firstAge == gap.lastAge ? "at \(gap.firstAge)" : "between \(gap.firstAge) and \(gap.lastAge)")
                                    + ", by up to \(Format.dollars(gap.worst / 12)) a month in today's dollars. It comes out of your savings.")
                        }
                        Spacer()
                        if let struck = life.crashed.first {
                            Toggle("Show a \(fall) crash at \(fork(struck))", isOn: $showsCrash)
                                .toggleStyle(.checkbox)
                                .help("Adds a crash the year you stop working to the chart and the table. It assumes you never win the loss back. The size follows your mix, with stocks falling 37% as they did in 2008")
                        }
                    }
                    legend
                    Sealed { chart }
                    if !life.stages.isEmpty {
                        StageTable(
                            stages: life.stages, events: Dictionary(events, uniquingKeysWith: { "\($0), \($1)" }),
                            detail: { index in AnyView(budgetTable(life.stages[index], index == 0 ? nil : life.stages[index - 1])) })
                    }
                    Button { showsYears.toggle() } label: {
                        HStack(spacing: 8) {
                            Image(systemName: showsYears ? "chevron.down" : "chevron.right").foregroundStyle(.secondary).frame(width: 12)
                            Text("Year by year").font(.title2).fontWeight(.semibold)
                            Text("in today's dollars").foregroundStyle(.secondary)
                        }
                        .contentShape(Rectangle())
                    }
                    .buttonStyle(.plain)
                    .help("Every year of your plan, with what you have saved by then")
                    if showsYears, let path = plan {
                        Sealed { SavingsTable(
                            years: path.years,
                            starts: Dictionary(
                                events, uniquingKeysWith: { "\($0), \($1)" })
                        )
                        .equatable() }
                    }
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
