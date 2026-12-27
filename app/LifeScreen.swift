import Charts
import SwiftUI

struct LifeScreen: View {
    let life: Life
    var scrolls = true
    @EnvironmentObject private var store: Store
    @Environment(\.colorScheme) private var colorScheme
    @AppStorage("lifeInTodaysDollars") private var inTodaysDollars = true
    @State private var opened = ""
    @State private var hoveredAge: Int?
    @State private var newExpense = ""
    @State private var isDeleting = false
    @State private var isNaming: Naming?
    @State private var gives: Set<String> = []
    @State private var isAskingBirth = false
    @State private var showsYnab = false
    @State private var showsDetails = false
    @State private var birth = Date()

    private static let today = ""

    private enum Unit { case age, dollars, percent }
    private enum Naming { case expense, decision }

    private struct Point: Identifiable {
        let step: Int
        let age: Int
        let dollars: Double
        var id: String { "\(step)|\(age)" }
    }

    private var lastAge: Int { life.steps.first?.years.last?.age ?? 65 }
    private var isChanged: Bool { life.steps.count > 1 }
    private var color: Color { Palette.categorical(0, colorScheme) }

    private func worth(_ year: LifeYear) -> Int { inTodaysDollars ? year.netWorthToday : year.netWorth }
    private func assets(_ year: LifeYear) -> Int { inTodaysDollars ? year.assetsToday : year.assets }

    private func ending(_ step: LifeStep?) -> Int { step?.years.last.map(worth) ?? 0 }

    private func short(_ cents: Int) -> String {
        let dollars = Double(abs(cents)) / 100
        let sign = cents < 0 ? "-" : ""
        if dollars >= 999_950 { return String(format: "%@$%.1fM", sign, dollars / 1_000_000) }
        if dollars >= 1_000 { return String(format: "%@$%.0fK", sign, dollars / 1_000) }
        return String(format: "%@$%.0f", sign, dollars)
    }

    private func result(_ step: LifeStep) -> String {
        step.runsOut.map { "runs out at \($0)" } ?? "\(short(ending(step))) at \(lastAge)"
    }

    private var answer: some View {
        let final = life.steps.last
        let difference = ending(final) - ending(life.steps.first)
        let home = final?.years.last.map(assets) ?? 0
        var details = [inTodaysDollars ? "In today's dollars" : "In future dollars"]
        if isChanged, final?.runsOut == nil {
            details.append(
                difference == 0
                    ? "the same as if nothing changed"
                    : "\(short(abs(difference))) \(difference < 0 ? "less" : "more") than if nothing changed")
        }
        if home > 0 { details.append("plus a home worth \(short(home))") }
        return VStack(alignment: .leading, spacing: 4) {
            Text(isChanged ? "With these decisions, and nothing else changing," : "If nothing changes,")
                .font(.title3)
                .foregroundStyle(.secondary)
            if let age = final?.runsOut {
                Text("you'd run out of money at \(age)")
                    .font(.system(size: 30, weight: .semibold))
                    .foregroundStyle(Palette.critical)
            } else {
                Text("you'd have about \(short(ending(final))) at \(lastAge)").font(.system(size: 30, weight: .semibold))
            }
            Text(details.joined(separator: ", ") + ".").foregroundStyle(.secondary)
        }
        .monospacedDigit()
    }

    private func start(_ decision: Decision) -> Int {
        max(decision.fromAge ?? 0, life.currentAge ?? 0)
    }

    private func move(_ decision: Decision, to entered: String) {
        let from = max(Int(entered) ?? decision.fromAgeFallback ?? 0, life.currentAge ?? 0)
        let length = decision.untilAge.map { max($0 - start(decision), 1) }
        store.setLife("decision", decision.name, "from_age", entered)
        if let length, store.notice == nil {
            store.setLife("decision", decision.name, "until_age", String(min(from + length, 120)))
        }
    }

    private func fork(_ step: LifeStep) -> Int {
        let first = life.currentAge ?? 0
        return max(life.decisions.first { $0.name == step.decision }?.fromAge ?? first, first)
    }

    private static let end = "end:"

    private var stops: [FlowStop] {
        let now = FlowStop(id: LifeScreen.today, when: "Now, at \(life.currentAge ?? 0)", title: "What I do now")
        let decisions = life.steps.dropFirst().compactMap { step in life.decisions.first { $0.name == step.decision } }
            .filter { start($0) <= lastAge }.map { decision in
            let suffix = decision.untilAge.map { "until \($0)" } ?? ""
            return FlowStop(
                id: decision.name, when: "At \(start(decision))" + (suffix.isEmpty ? "" : ", \(suffix)"),
                title: decision.name, age: typedAge(decision), ageDefault: defaultAge(decision), ageSuffix: suffix)
        }
        let final = life.steps.last
        let end = FlowStop(
            id: LifeScreen.end, when: "At \(final?.runsOut ?? lastAge)",
            title: final?.runsOut == nil ? short(ending(final)) : "Out of money", age: typed(life.entry("end_age"), .age),
            ageDefault: fallback(life.entry("end_age"), .age), isEnd: true,
            isBad: final?.runsOut != nil)
        return [now] + decisions + [end]
    }

    private func setAge(_ stop: String, _ age: String) {
        if stop == LifeScreen.end {
            store.setLife("base", "", "end_age", age)
        } else if let decision = life.decisions.first(where: { $0.name == stop }) {
            move(decision, to: age)
        }
    }

    private var chart: some View {
        let last = life.steps.count - 1
        let points = life.steps.enumerated().flatMap { index, step in
            step.years.filter { index == last || index == 0 || $0.age >= fork(step) - 1 }.map {
                Point(step: index, age: $0.age, dollars: Double(worth($0)) / 100)
            }
        }
        let first = life.currentAge ?? 0
        return Chart {
            ForEach(points) { point in
                LineMark(
                    x: .value("Age", point.age), y: .value("Net worth", point.dollars),
                    series: .value("Step", point.step)
                )
                .lineStyle(StrokeStyle(lineWidth: point.step == last ? 3 : 2, lineCap: .round, lineJoin: .round))
                .foregroundStyle(point.step == last ? color : Color.secondary.opacity(0.35))
            }
            ForEach(life.steps.dropFirst(), id: \.decision) { step in
                if let year = life.steps.last?.years.first(where: { $0.age == fork(step) }) {
                    PointMark(x: .value("Age", year.age), y: .value("Net worth", Double(worth(year)) / 100))
                        .symbolSize(step.decision == opened ? 190 : 60)
                        .foregroundStyle(color)
                }
            }
            if let hoveredAge, let year = life.steps.last?.years.first(where: { $0.age == hoveredAge }) {
                RuleMark(x: .value("Age", hoveredAge))
                    .lineStyle(StrokeStyle(lineWidth: 1))
                    .foregroundStyle(Color.secondary.opacity(0.5))
                    .annotation(position: .top, overflowResolution: .init(x: .fit(to: .chart), y: .fit(to: .chart))) {
                        VStack(alignment: .leading, spacing: 2) {
                            Text("\(short(worth(year))) at \(hoveredAge)").fontWeight(.semibold)
                            if isChanged, let before = life.steps.first?.years.first(where: { $0.age == hoveredAge }) {
                                Text("\(short(worth(before))) if nothing changed").foregroundStyle(.secondary)
                            }
                        }
                        .font(.callout)
                        .monospacedDigit()
                        .padding(8)
                        .background(RoundedRectangle(cornerRadius: 6).fill(.background).shadow(radius: 2))
                    }
            }
        }
        .chartXSelection(value: $hoveredAge)
        .chartXScale(domain: first...max(lastAge, first + 1))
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
        guard let index = life.steps.firstIndex(where: { $0.decision == step.decision }), index > 0 else { return "" }
        let difference = ending(step) - ending(life.steps[index - 1])
        return difference == 0 ? "no change" : (difference > 0 ? "+" : "") + short(difference)
    }

    private func outcome(_ step: LifeStep?) -> some View {
        let isFirst = step?.decision.isEmpty == true
        let isLater = step.map { !isFirst && fork($0) > lastAge } ?? false
        return Text(isLater ? "after \(lastAge)" : step.map { isFirst || $0.runsOut != nil ? result($0) : change($0) } ?? "")
            .foregroundStyle(step?.runsOut == nil ? (isFirst ? Color.primary : .secondary) : Palette.critical)
            .help(isFirst ? "Where you end up if nothing changes" : isLater ? "This happens after the last age shown. Look ahead further to see it" : "How much this decision changes where you end up")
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
                Text(title).fontWeight(.medium).frame(width: 170, alignment: .leading).contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .help("See and change this below")
            HStack(spacing: 6) {
                Text("at").foregroundStyle(.secondary)
                if let decision {
                    EditCell(text: typedAge(decision), prompt: defaultAge(decision), width: 48, isWholeNumber: true) {
                        move(decision, to: $0)
                    }
                    .help("The age this happens")
                } else {
                    EditCell(
                        text: written(life.value("current_age"), .age), prompt: written(life.ageFromBirth, .age), width: 48,
                        isWholeNumber: true
                    ) { store.setLife("base", "", "current_age", $0) }
                    .help("Your age, from your date of birth. Type another to try it, or clear it to go back")
                }
            }
            .frame(width: 80, alignment: .leading)
            Button { opened = name } label: {
                HStack {
                    Spacer(minLength: 0)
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

    private var timeline: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack {
                Text("Your decisions").font(.title2).fontWeight(.semibold)
                Spacer()
                Menu("Add a decision") {
                    ForEach(life.templates, id: \.self) { template in
                        Button(template) { if let name = store.addDecision(template) { opened = name } }
                    }
                }
                .fixedSize()
                .help("Pick the closest one; everything about it can be changed")
            }
            .padding(.bottom, 10)
            row(LifeScreen.today, title: "What I do now", step: life.steps.first)
            ForEach(life.decisions) { decision in
                Divider()
                row(
                    decision.name, title: decision.name,
                    step: life.steps.first { !$0.decision.isEmpty && $0.decision == decision.name }, decision: decision)
            }
        }
    }

    private func shown(_ editor: some View, _ isShown: Bool) -> some View {
        editor.opacity(isShown ? 1 : 0).disabled(!isShown).allowsHitTesting(isShown).accessibilityHidden(!isShown)
    }

    private var settings: some View {
        ViewThatFits(in: .horizontal) {
            HStack(alignment: .top, spacing: 24) {
                timeline.frame(width: 450)
                panel.frame(minWidth: 670, idealWidth: 670, maxWidth: .infinity)
            }
            VStack(alignment: .leading, spacing: 20) {
                timeline
                panel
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
            ZStack(alignment: .topLeading) {
                shown(baseEditor, decision == nil)
                ForEach(life.decisions) { shown(decisionEditor($0), $0.name == opened) }
            }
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
        for item in items { store.setLife("default", decision.name, item, "") }
    }

    private func change(_ decision: Decision, _ item: String, _ unit: Unit, width: CGFloat) -> some View {
        let entry = effect(decision, item)
        return EditCell(text: typed(entry, unit), prompt: fallback(entry, unit), width: width) { set(decision, item, $0) }
            .help(hint(entry, unit))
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

    private func monthly(_ entry: LifeValue?, save: @escaping (String) -> Void) -> some View {
        EditCell(text: entry?.isTyped == true ? perMonth(entry?.value) : "", prompt: perMonth(entry?.fallback ?? 0), width: 100) { entered in
            let digits = entered.filter { !"$, ".contains($0) }
            save(Double(digits).map { String(format: "%.2f", $0 * 12) } ?? entered)
        }
        .help(
            "\(Format.dollars(entry?.value ?? 0)) a year. "
                + (entry?.isTyped == true ? "Clear this to go back to the default, \(perMonth(entry?.fallback ?? 0)) a month" : "This is the default. Type to change it"))
    }

    private func remove(_ title: String, _ action: @escaping () -> Void) -> some View {
        Button(action: action) { Image(systemName: "minus.circle") }
            .buttonStyle(.plain)
            .foregroundStyle(.tertiary)
            .help("Remove \(title)")
    }

    private func baseMoney(_ item: String, isRemovable: Bool = false) -> some View {
        GridRow {
            Text(title(item)).lineLimit(1)
            monthly(life.entry(item)) { store.setLife("base", "", item, $0) }
            if isRemovable { remove(title(item)) { store.setLife("default", "", item, "") } }
        }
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
        return HStack(alignment: .top, spacing: 40) {
            Grid(alignment: .trailing, horizontalSpacing: 12, verticalSpacing: 6) {
                GridRow {
                    Text("").gridColumnAlignment(.leading)
                    Text("Each month")
                }
                .font(.caption)
                .foregroundStyle(.secondary)
                baseMoney("pay")
                ForEach(expenses) { baseMoney($0.item, isRemovable: true) }
                GridRow {
                    EditCell(text: newExpense, prompt: "Add an expense", width: 200, alignment: .leading) { name in
                        if !name.isEmpty { store.setLife("base", "", "expense:\(name)", "") }
                    }
                }
                GridRow {
                    Text(left < 0 ? "Short by" : "Savings").fontWeight(.semibold)
                    Text(Format.dollars(abs(left) / 12)).padding(.trailing, 6)
                }
                .foregroundStyle(left < 0 ? Palette.critical : Palette.good)
                baseMoney("retirement")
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
                baseField("Investment growth", "growth", .percent,
                    about: "How much your investments grow in a typical year, before tax. By default it follows your mix: 7.5% for stocks, in line with big banks' forecasts, and 4% for everything else.\n\nThis matters more than any other number here. One point less over 40 years can cut the result by a third.")
                GridRow {
                    HStack(spacing: 6) {
                        Spacer(minLength: 0)
                        Text(life.entry("growth")?.isTyped != true ? "From your mix, \(life.stocksPercent)% stocks" : "Your mix suggests \(plain(life.mixGrowth))")
                        if life.entry("growth")?.isTyped == true {
                            Button("Use") { store.setLife("base", "", "growth", "") }
                                .buttonStyle(.link)
                                .help("Follow your mix, \(life.stocksPercent)% stocks, as it changes")
                        }
                    }
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .frame(height: 16)
                    .gridCellColumns(2)
                }
                baseField("Pay and prices rise", "raise", .percent,
                    about: "Inflation. Your pay, 401(k) and costs all go up by this much each year, so your pay keeps up with prices but never gets ahead. For a real raise, add a decision.")
                GridRow {
                    Button { showsDetails.toggle() } label: {
                        Label("Fine details", systemImage: showsDetails ? "chevron.down" : "chevron.right").contentShape(Rectangle())
                    }
                    .buttonStyle(.plain)
                    .foregroundStyle(.secondary)
                    .padding(.top, 6)
                    .help("Taxes, spending that creeps up, and the crash test. These already have sensible values")
                }
                if showsDetails {
                    baseField("Tax drag", "tax_drag", .percent,
                    about: "The part of each year's growth you lose to tax. At 20%, growth of 8% leaves you 6.4%. It covers tax on dividends and on gains when you sell. Your 401(k) and IRAs don't pay it.")
                    baseField("Spending creeps up", "creep", .percent,
                    about: "People tend to spend more as they earn more. While you're working, your costs rise this much a year on top of inflation. At 1%, a $1,000 cost becomes about $1,220 after 20 years, in today's dollars. Type 0 for none.")
                    baseField("Tax on 401(k) withdrawals", "withdraw_tax", .percent,
                    about: "What you lose to tax when you take money out of retirement accounts, which the plan spends last. Before 60, another 10% goes to a penalty.\n\nRoth money is mostly tax-free after 59½, but employer matches often aren't Roth, so 10% is a middle guess. You have \(short(life.retirementToday)) in these accounts.")
                    baseField("Crash to survive", "crash", .percent,
                    about: "A stress test for the earliest retirement age. It assumes you lose this much the year you stop working, and never win it back. It doesn't change the chart.\n\nBy default it follows your mix, with stocks falling 37% as they did in 2008.")
                }
            }
            Spacer(minLength: 0)
        }
        .monospacedDigit()
    }

    private func set(_ decision: Decision, _ item: String, _ value: String) {
        store.setLife("decision", decision.name, item, value)
    }

    private func addChange(_ decision: Decision) -> some View {
        let expenses = life.base.map(\.item).filter { $0.hasPrefix("expense:") }
        let used = Set(decision.effects.map { target($0.item) })
        return Menu {
            ForEach((["pay", "retirement"] + expenses + ["growth"]).filter { !used.contains($0) }, id: \.self) { name in
                Button(title(name)) { set(decision, "set:\(name)", "") }
            }
            Divider()
            Button("Something new each month…") {
                newExpense = ""
                isNaming = .expense
            }
            if value(decision, "add:pay") == nil {
                Button("Extra income each month") { set(decision, "add:pay", "") }
            }
            if !used.contains("spending") {
                Button("Spending less overall") { set(decision, "spending", "") }
            }
            if !used.contains("health_until_65") {
                Button("Health insurance until 65") { set(decision, "health_until_65", "") }
            }
            if !used.contains("market_drop") {
                Button("A fall in the market") { set(decision, "market_drop", "") }
            }
            if !used.contains("one_off") {
                Button("A one-time cost or windfall") { set(decision, "one_off", "") }
            }
            if !used.contains("asset_price") {
                Button("Buying a home") {
                    for item in ["asset_price", "asset_growth", "asset_down", "asset_rate"] {
                        set(decision, item, "")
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
        let years = Double(start(decision) - (life.currentAge ?? 0))
        let growth = 1 + Double(value(decision, "asset_growth") ?? 0) / 10_000
        let then = Double(price) * pow(growth, years) / pow(1 + Double(life.value("raise") ?? 0) / 10_000, years)
        let upFront = then * Double(down) / 10_000
        let each = payment(then - upFront, Double(value(decision, "asset_rate") ?? 0) / 10_000)
        return VStack(alignment: .leading, spacing: 10) {
            HStack(spacing: 8) {
                Text("Buy a home for")
                change(decision, "asset_price", .dollars, width: 120)
                Text("rising")
                change(decision, "asset_growth", .percent, width: 70)
                Text("a year")
                remove("the home") {
                    drop(decision, ["asset_price", "asset_growth", "asset_down", "asset_rate"])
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
            Text(
                hasMortgage
                    ? "\(short(Int(upFront))) up front, then about \(Format.dollars(Int(each))) a month. Both are already counted."
                    : "\(short(Int(then))) comes out of your savings at \(start(decision))."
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
                Text("Costs me").tag(false)
                Text("Gives me").tag(true)
            }
            .labelsHidden()
            .fixedSize()
            EditCell(text: amount == 0 ? "" : written(abs(amount), .dollars), prompt: "$0", width: 120) { entered in
                let plain = entered.filter { !"-$, ".contains($0) }
                set(decision, "one_off", plain.isEmpty ? "" : (isWindfall ? "" : "-") + plain)
            }
            Text("once")
            remove("the one-time amount") { drop(decision, ["one_off"]) }
        }
    }

    private func changeLine(_ decision: Decision, _ effect: LifeValue) -> some View {
        let name = target(effect.item)
        let isAdded = effect.item.hasPrefix("add:")
        let now = life.value(name) ?? 0
        let ownsHome = name == "expense:Rent / owning" && value(decision, "asset_price") != nil
        let save = { (value: String) in set(decision, effect.item, value) }
        return GridRow {
            Text(ownsHome ? "Taxes and fees, not rent" : isAdded && name == "pay" ? "Extra income, after tax" : title(effect.item)).lineLimit(1).gridColumnAlignment(.leading)
                .help(ownsHome ? "Replaces your rent: property tax, common charges, insurance and repairs" : "")
            Text(isAdded ? "" : isYearly(name) ? perMonth(now) : written(now, unit(name))).foregroundStyle(.secondary)
            Image(systemName: isAdded ? "plus" : "arrow.right").foregroundStyle(.secondary)
                .help(isAdded ? "Added on top of whatever it is at that point" : "Replaces what it was")
            if isYearly(name) {
                monthly(effect, save: save)
            } else {
                change(decision, effect.item, unit(name), width: 100)
            }
            Text(isYearly(name) ? "a month" : "a year").foregroundStyle(.secondary).gridColumnAlignment(.leading)
            remove(title(effect.item)) { drop(decision, [effect.item]) }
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
            Text("of what I spend then")
            remove("this") { drop(decision, ["spending"]) }
        }
        .help("Applies to every cost except a mortgage, health insurance and any cost listed here. To set one yourself, such as travel, use Add a change")
    }

    private func health(_ decision: Decision) -> some View {
        HStack(spacing: 8) {
            Text("Health insurance")
            monthly(effect(decision, "health_until_65")) { set(decision, "health_until_65", $0) }
            Text("a month until 65, when Medicare starts")
            remove("health insurance") { drop(decision, ["health_until_65"]) }
        }
    }

    private func earliest(_ decision: Decision) -> some View {
        HStack(spacing: 10) {
            if let age = decision.earliestSafe {
                Text(
                    age == decision.earliest
                        ? "Do this from **\(age)** and your money lasts to \(life.lastsTo), even if you lose \(fall) in a crash that year."
                        : "Do this from **\(age)** and your money lasts to \(life.lastsTo), even if you lose \(fall) in a crash that year. Without a crash, from \(decision.earliest ?? age)."
                )
                Button("Use \(age)") { move(decision, to: String(age)) }
                    .disabled(age == start(decision))
                    .help("Move this decision to \(age)")
            } else if let age = decision.earliest {
                Text("Do this from **\(age)** and your money lasts to \(life.lastsTo), but not if you lose \(fall) in a crash that year.")
                    .foregroundStyle(Palette.critical)
            } else {
                Text("With the rest of your path, no age makes your money last to \(life.lastsTo).")
                    .foregroundStyle(Palette.critical)
            }
        }
        .fixedSize(horizontal: false, vertical: true)
        .frame(maxWidth: 620, minHeight: 34, alignment: .leading)
        .help("Keeps everything else on your path where it is. The size of the fall is under What I do now")
    }

    private func decisionEditor(_ decision: Decision) -> some View {
        let lines = decision.effects.filter { target($0.item) != $0.item }
        return VStack(alignment: .leading, spacing: 14) {
            if let pay = value(decision, "set:pay"), pay < life.value("pay") ?? 0 { earliest(decision) }
            if value(decision, "asset_price") != nil { home(decision) }
            if let percent = value(decision, "market_drop") { drop(decision, percent) }
            if let amount = value(decision, "one_off") { oneOff(decision, amount) }
            if !lines.isEmpty {
                Grid(alignment: .trailing, horizontalSpacing: 12, verticalSpacing: 7) {
                    ForEach(lines) { effect in
                        changeLine(decision, effect)
                    }
                }
            }
            if value(decision, "spending") != nil { spending(decision) }
            if value(decision, "health_until_65") != nil { health(decision) }
            if decision.effects.isEmpty {
                Text("Nothing changes yet. Add what this decision changes.").foregroundStyle(.secondary)
            }
        }
        .monospacedDigit()
    }

    private func controls(_ decision: Decision) -> some View {
        HStack(spacing: 14) {
            addChange(decision)
            HStack(spacing: 6) {
                Text("Lasts").foregroundStyle(.secondary).fixedSize()
                Picker(
                    "Lasts",
                    selection: Binding(
                        get: { decision.untilAge != nil },
                        set: { ends in
                            guard ends != (decision.untilAge != nil) else { return }
                            set(decision, "until_age", ends ? String(start(decision) + 5) : "")
                        })
                ) {
                    Text("for good").tag(false)
                    Text("until age").tag(true)
                }
                .labelsHidden()
                .fixedSize()
                if let until = decision.untilAge {
                    EditCell(text: String(until), width: 48, isWholeNumber: true) { entered in
                        guard let age = Int(entered) else { return }
                        set(decision, "until_age", String(max(age, start(decision) + 1)))
                    }
                }
            }
            .help(
                value(decision, "asset_price") == nil
                    ? "Whether these changes stay, or stop at some age"
                    : "Whether the monthly changes stay, or stop at some age. The home and its mortgage stay either way")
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
                    set(decision, "add:expense:\(name)", "")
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
                settings
                if life.steps.isEmpty {
                    Text("Add your date of birth under “What I do now” to see where you end up.").font(.title3)
                } else {
                    FlowView(stops: stops, color: color, selected: opened, select: { opened = $0 }, setAge: setAge)
                    HStack(alignment: .top) {
                        answer
                        Spacer()
                        Toggle("In today's dollars", isOn: $inTodaysDollars)
                            .toggleStyle(.switch)
                            .help("Take out rising prices, so future amounts can be compared with money now")
                    }
                    chart
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
