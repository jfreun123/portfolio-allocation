import Charts
import SwiftUI

struct LifeScreen: View {
    let life: Life
    var scrolls = true
    @EnvironmentObject private var store: Store
    @Environment(\.colorScheme) private var colorScheme
    @AppStorage("lifeInTodaysDollars") private var inTodaysDollars = true
    @State private var opened: String?
    @State private var hoveredAge: Int?
    @State private var newExpense = ""
    @State private var isDeleting = false
    @State private var isAskingBirth = false
    @State private var birth = Date()

    private static let today = ""

    private enum Unit { case age, dollars, percent }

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
        let from = max(Int(entered) ?? 0, life.currentAge ?? 0)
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

    private var stops: [FlowStop] {
        let now = FlowStop(id: "now", when: "Now, at \(life.currentAge ?? 0)", title: "What I do now")
        let decisions = life.decisions.filter { $0.isOn && start($0) <= lastAge }.map { decision in
            let from = "At \(start(decision))"
            return FlowStop(
                id: "decision:\(decision.name)", when: decision.untilAge.map { "\(from), until \($0)" } ?? from,
                title: decision.name)
        }
        let final = life.steps.last
        let end = FlowStop(
            id: "end", when: "At \(final?.runsOut ?? lastAge)",
            title: final?.runsOut == nil ? short(ending(final)) : "Out of money", isEnd: true, isBad: final?.runsOut != nil)
        return [now] + decisions + [end]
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
                        .symbolSize(60)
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

    private func row(_ name: String, title: String, step: LifeStep?, decision: Decision? = nil) -> some View {
        let isOpen = opened == name
        let toggle = {
            newExpense = ""
            opened = isOpen ? nil : name
        }
        return HStack(spacing: 12) {
            if let decision {
                Button {
                    store.setLife("decision", decision.name, "on", decision.isOn ? "0" : "1")
                } label: {
                    Image(systemName: decision.isOn ? "checkmark.circle.fill" : "circle")
                        .font(.title2)
                        .foregroundStyle(decision.isOn ? color : Color.secondary)
                }
                .buttonStyle(.plain)
                .help(decision.isOn ? "Take this off your path" : "Put this on your path")
            } else {
                Image(systemName: "person.circle.fill").font(.title2).foregroundStyle(color)
            }
            Button(action: toggle) {
                Text(title).fontWeight(.medium).frame(width: 230, alignment: .leading).contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .help(isOpen ? "Close" : "See and change what goes into this")
            HStack(spacing: 6) {
                Text("at").foregroundStyle(.secondary)
                if let decision {
                    EditCell(text: written(decision.fromAge, .age), prompt: "now", width: 48, isWholeNumber: true) {
                        move(decision, to: $0)
                    }
                    .help("The age this happens. Decisions line up by age")
                } else {
                    EditCell(
                        text: written(life.value("current_age"), .age), prompt: written(life.ageFromBirth, .age), width: 48,
                        isWholeNumber: true
                    ) { store.setLife("base", "", "current_age", $0) }
                    .help("Your age, from your date of birth. Type another to try it, or clear it to go back")
                }
            }
            .frame(width: 80, alignment: .leading)
            Button(action: toggle) {
                HStack(spacing: 12) {
                    Text(step.map(result) ?? "").foregroundStyle(step?.runsOut == nil ? Color.primary : Palette.critical)
                        .frame(width: 170, alignment: .trailing)
                    Text(step.map(change) ?? "").foregroundStyle(.secondary).frame(width: 100, alignment: .trailing)
                    Spacer()
                    Image(systemName: isOpen ? "chevron.up" : "chevron.down").foregroundStyle(.tertiary)
                }
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .help(decision == nil ? "Where you end up if nothing changes" : "Where you end up after this, and how much this one changed it")
        }
        .font(.title3)
        .monospacedDigit()
        .lineLimit(1)
        .padding(.vertical, 9)
        .opacity(decision?.isOn == false && !isOpen ? 0.6 : 1)
    }

    private var timeline: some View {
        VStack(alignment: .leading, spacing: 0) {
            row(LifeScreen.today, title: "What I do now", step: life.steps.first)
            if opened == LifeScreen.today { baseEditor.padding(.leading, 36).padding(.bottom, 16) }
            ForEach(life.decisions) { decision in
                Divider()
                row(
                    decision.name, title: decision.name,
                    step: life.steps.first { !$0.decision.isEmpty && $0.decision == decision.name }, decision: decision)
                if opened == decision.name {
                    decisionEditor(decision).id(decision.name).padding(.leading, 36).padding(.bottom, 16)
                }
            }
            Divider()
            Menu("Add a decision") {
                ForEach(life.templates, id: \.self) { template in
                    Button(template) { if let name = store.addDecision(template) { opened = name } }
                }
            }
            .fixedSize()
            .padding(.top, 14)
            .help("Pick the closest one; everything about it can be changed")
        }
    }

    private func written(_ value: Int?, _ unit: Unit) -> String {
        guard let value else { return "" }
        switch unit {
        case .age: return String(value)
        case .dollars: return value % 100 == 0 ? Format.dollars(value) : Format.money(value)
        case .percent: return String(format: "%.2f%%", Double(value) / 100)
        }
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

    private func monthly(_ yearly: Int?, save: @escaping (String) -> Void) -> some View {
        EditCell(text: yearly.map { Format.dollars(Int((Double($0) / 12).rounded())) } ?? "", prompt: "$0", width: 100) {
            entered in
            let digits = entered.filter { !"$, ".contains($0) }
            save(Double(digits).map { String(format: "%.2f", $0 * 12) } ?? entered)
        }
    }

    private func remove(_ title: String, _ action: @escaping () -> Void) -> some View {
        Button(action: action) { Image(systemName: "minus.circle") }
            .buttonStyle(.plain)
            .foregroundStyle(.tertiary)
            .help("Remove \(title)")
    }

    private func baseMoney(_ item: String, isRemovable: Bool = false) -> some View {
        let save = { (value: String) in
            store.setLife("base", "", item, value.isEmpty && isRemovable ? "0" : value)
        }
        return GridRow {
            Text(title(item)).lineLimit(1)
            monthly(life.value(item), save: save)
            EditCell(text: written(life.value(item), .dollars), prompt: "$0", width: 110, save: save)
            if isRemovable { remove(title(item)) { store.setLife("base", "", item, "") } }
        }
    }

    private func baseField(_ name: String, _ item: String, _ unit: Unit, prompt: String = "0%", help: String) -> some View {
        GridRow {
            Text(name)
            EditCell(text: written(life.value(item), unit), prompt: prompt, width: 130, isWholeNumber: unit == .age) {
                store.setLife("base", "", item, $0)
            }
        }
        .help(help)
    }

    private var baseEditor: some View {
        let expenses = life.base.filter { $0.item.hasPrefix("expense:") }
        let left = (life.value("pay") ?? 0) - expenses.reduce(0) { $0 + $1.value }
        return HStack(alignment: .top, spacing: 64) {
            Grid(alignment: .trailing, horizontalSpacing: 12, verticalSpacing: 6) {
                GridRow {
                    Text("").gridColumnAlignment(.leading)
                    Text("Monthly")
                    Text("Yearly")
                }
                .font(.caption)
                .foregroundStyle(.secondary)
                baseMoney("pay")
                ForEach(expenses) { baseMoney($0.item, isRemovable: true) }
                GridRow {
                    EditCell(text: newExpense, prompt: "Add an expense", width: 200, alignment: .leading) { name in
                        if !name.isEmpty { store.setLife("base", "", "expense:\(name)", "0") }
                    }
                }
                GridRow {
                    Text(left < 0 ? "Short by" : "Savings").fontWeight(.semibold)
                    Text(Format.dollars(abs(left) / 12))
                    Text(Format.dollars(abs(left)))
                }
                .foregroundStyle(left < 0 ? Palette.critical : Palette.good)
                baseMoney("retirement")
            }
            Grid(alignment: .trailing, horizontalSpacing: 16, verticalSpacing: 6) {
                GridRow {
                    Text("Date of birth").gridColumnAlignment(.leading)
                    birthday
                }
                baseField("Look ahead to age", "end_age", .age, prompt: "65", help: "Where the path ends")
                baseField("Starting amount", "start", .dollars, prompt: Format.dollars(life.today), help: "Leave it empty to follow today's net worth from the yearly review")
                baseField("Investment growth", "growth", .percent, help: "How much investments grow each year, before tax")
                baseField("Tax drag", "tax_drag", .percent, help: "The part of growth that goes to tax")
                GridRow {
                    Text("After-tax growth").foregroundStyle(.secondary)
                    Text(String(format: "%.2f%%", Double(life.value("growth") ?? 0) * (10_000 - Double(life.value("tax_drag") ?? 0)) / 1_000_000))
                        .foregroundStyle(.secondary)
                        .padding(.trailing, 6)
                }
                baseField("Pay and prices rise", "raise", .percent, help: "How much pay, contributions and expenses go up each year. Today's dollars takes this back out")
            }
            Spacer(minLength: 0)
        }
        .monospacedDigit()
    }

    private func addChange(_ decision: Decision) -> some View {
        let expenses = life.base.map(\.item).filter { $0.hasPrefix("expense:") }
        let used = Set(decision.effects.map { target($0.item) })
        let targets = (["pay", "retirement"] + expenses + ["growth"]).filter { !used.contains($0) }
        return Menu("Add a change") {
            ForEach(targets, id: \.self) { name in
                Button(title(name)) {
                    store.setLife("decision", decision.name, "set:\(name)", written(life.value(name) ?? 0, unit(name)))
                }
            }
            Divider()
            ForEach(["one_off", "asset_price", "asset_growth"].filter { !used.contains($0) }, id: \.self) { name in
                Button(title(name)) { store.setLife("decision", decision.name, name, "0") }
            }
        }
        .fixedSize()
        .help("Choose something else this decision changes")
    }

    private func wayMenu(_ decision: Decision, _ effect: LifeValue) -> some View {
        let isSet = effect.item.hasPrefix("set:")
        let name = target(effect.item)
        return Button(isSet ? "becomes" : "goes up by") {
            store.setLife("decision", decision.name, effect.item, "")
            store.setLife("decision", decision.name, (isSet ? "add:" : "set:") + name, written(effect.value, unit(name)))
        }
        .buttonStyle(.plain)
        .foregroundStyle(.secondary)
        .help("Click to switch between a new amount and a change to the amount now")
    }

    private func decisionEditor(_ decision: Decision) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 12) {
                Text("Name").foregroundStyle(.secondary)
                EditCell(text: decision.name, width: 200, alignment: .leading) { name in
                    if !name.isEmpty, store.renameDecision(decision.name, to: name) { opened = name }
                }
                Text("Lasts").foregroundStyle(.secondary)
                Picker(
                    "Lasts",
                    selection: Binding(
                        get: { decision.untilAge != nil },
                        set: { ends in
                            guard ends != (decision.untilAge != nil) else { return }
                            store.setLife("decision", decision.name, "until_age", ends ? String(start(decision) + 5) : "")
                        })
                ) {
                    Text("For good").tag(false)
                    Text("Until age").tag(true)
                }
                .labelsHidden()
                .fixedSize()
                .help("Whether these changes stay, or stop at some age")
                if let until = decision.untilAge {
                    EditCell(text: String(until), width: 48, isWholeNumber: true) { entered in
                        guard let age = Int(entered) else { return }
                        store.setLife("decision", decision.name, "until_age", String(max(age, start(decision) + 1)))
                    }
                    .help("The changes stop at this age")
                }
                Button("Delete…") { isDeleting = true }
                    .help("Remove this decision for good. To only take it off your path, use the tick")
                    .confirmationDialog("Delete “\(decision.name)”?", isPresented: $isDeleting) {
                        Button("Delete", role: .destructive) {
                            store.deleteDecision(decision.name)
                            opened = nil
                        }
                    }
            }
            Grid(alignment: .trailing, horizontalSpacing: 14, verticalSpacing: 6) {
                GridRow {
                    Text("What changes, in today's money").gridColumnAlignment(.leading)
                    Text("").gridColumnAlignment(.leading)
                    Text("Monthly")
                    Text("Yearly or total")
                    Text("Now")
                }
                .font(.caption)
                .foregroundStyle(.secondary)
                ForEach(decision.effects) { effect in
                    let save = { (value: String) in
                        store.setLife("decision", decision.name, effect.item, value.isEmpty ? "0" : value)
                    }
                    GridRow {
                        Text(title(effect.item))
                        if target(effect.item) != effect.item { wayMenu(decision, effect) } else { Text("") }
                        if isYearly(effect.item) { monthly(effect.value, save: save) } else { Text("") }
                        EditCell(text: written(effect.value, unit(effect.item)), width: 120, save: save)
                        Text(target(effect.item) == effect.item ? "" : written(life.value(target(effect.item)) ?? 0, unit(effect.item)))
                            .foregroundStyle(.secondary)
                        remove(title(effect.item)) { store.setLife("decision", decision.name, effect.item, "") }
                    }
                }
            }
            .monospacedDigit()
            HStack(spacing: 12) {
                addChange(decision)
                EditCell(text: newExpense, prompt: "Add a new expense", width: 200, alignment: .leading) { name in
                    if !name.isEmpty { store.setLife("decision", decision.name, "add:expense:\(name)", "0") }
                }
            }
            if decision.effects.contains(where: { $0.item == "one_off" }) {
                Text("A one-off amount is money coming in. Put a minus in front for money going out.")
                    .font(.callout).foregroundStyle(.secondary)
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
                HStack(alignment: .top) {
                    if life.steps.isEmpty {
                        Text("Add your date of birth under “What I do now” to see where you end up.").font(.title3)
                    } else {
                        answer
                    }
                    Spacer()
                    Toggle("In today's dollars", isOn: $inTodaysDollars)
                        .toggleStyle(.switch)
                        .help("Take out rising prices, so future amounts can be compared with money now")
                }
                if !life.steps.isEmpty {
                    FlowView(stops: stops, color: color)
                    chart
                }
                timeline
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
