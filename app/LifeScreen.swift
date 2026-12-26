import Charts
import SwiftUI

struct LifeScreen: View {
    let life: Life
    var scrolls = true
    @EnvironmentObject private var store: Store
    @Environment(\.colorScheme) private var colorScheme
    @AppStorage("lifeInTodaysDollars") private var inTodaysDollars = true
    @AppStorage("lifeToAge") private var toAge = 65
    @State private var hidden: Set<String> = []
    @State private var focused = ""
    @State private var editing = ""
    @State private var hoveredAge: Int?
    @State private var newExpense = ""
    @State private var renaming: String?
    @State private var newName = ""
    @State private var isDeleting = false
    @State private var showsYears = false
    @State private var showsWorkings = false
    @State private var isAskingBirth = false
    @State private var birth = Date()

    private struct Point: Identifiable {
        let path: String
        let age: Int
        let dollars: Double
        var id: String { "\(path)|\(age)" }
    }

    private enum Unit { case age, dollars, percent }

    private var focus: LifePath? {
        life.paths.first { $0.name == focused } ?? life.paths.first
    }

    private var lastAge: Int { life.paths.first?.years.last?.age ?? 90 }

    private var shownAge: Int { min(toAge, lastAge) }

    private var ageChoices: [Int] {
        let current = life.currentAge ?? 0
        let usual = [30, 35, 40, 50, 60, 65, 75, 85].filter { $0 > current && $0 < lastAge }
        return Array(Set(usual + [shownAge, lastAge])).sorted()
    }

    private func worth(_ year: LifeYear) -> Int { inTodaysDollars ? year.netWorthToday : year.netWorth }
    private func low(_ year: LifeYear) -> Int { inTodaysDollars ? year.lowToday : year.low }
    private func high(_ year: LifeYear) -> Int { inTodaysDollars ? year.highToday : year.high }
    private func assets(_ year: LifeYear) -> Int { inTodaysDollars ? year.assetsToday : year.assets }
    private func invested(_ year: LifeYear) -> Int { inTodaysDollars ? year.investedToday : year.invested }

    private func color(_ name: String) -> Color {
        Palette.categorical(life.paths.firstIndex { $0.name == name } ?? 0, colorScheme)
    }

    private func short(_ dollars: Double) -> String {
        let size = abs(dollars)
        let sign = dollars < 0 ? "-" : ""
        if size >= 10_000_000 { return String(format: "%@$%.0fM", sign, size / 1_000_000) }
        if size >= 1_000_000 { return String(format: "%@$%.1fM", sign, size / 1_000_000) }
        if size >= 1_000 { return String(format: "%@$%.0fK", sign, size / 1_000) }
        return String(format: "%@$%.0f", sign, size)
    }

    private func chance(_ share: Int) -> String {
        if share == 10_000 { return "over 99%" }
        if share == 0 { return "under 1%" }
        return share > 9_900 ? "over 99%" : share < 100 ? "under 1%" : "\(Int((Double(share) / 100).rounded()))%"
    }

    private func chanceColor(_ share: Int) -> Color {
        share >= 9_000 ? Palette.good : share >= 7_500 ? .primary : Palette.critical
    }

    private var chart: some View {
        let points = life.paths.filter { !hidden.contains($0.name) }.flatMap { path in
            path.years.filter { $0.age <= shownAge }.map {
                Point(path: path.name, age: $0.age, dollars: Double(worth($0)) / 100)
            }
        }
        let band = focus.flatMap { hidden.contains($0.name) ? nil : $0.years.filter { $0.age <= shownAge } } ?? []
        let current = life.currentAge ?? 0
        return Chart {
            ForEach(band) { year in
                AreaMark(
                    x: .value("Age", year.age), yStart: .value("Bad luck", Double(low(year)) / 100),
                    yEnd: .value("Good luck", Double(high(year)) / 100)
                )
                .foregroundStyle(color(focus?.name ?? "").opacity(0.13))
            }
            ForEach(points) { point in
                LineMark(
                    x: .value("Age", point.age), y: .value("Net worth", point.dollars),
                    series: .value("Path", point.path)
                )
                .lineStyle(StrokeStyle(lineWidth: point.path == focus?.name ? 3 : 2, lineCap: .round, lineJoin: .round))
                .foregroundStyle(color(point.path))
            }
            if let hoveredAge {
                RuleMark(x: .value("Age", hoveredAge))
                    .lineStyle(StrokeStyle(lineWidth: 1))
                    .foregroundStyle(Color.secondary.opacity(0.6))
            }
        }
        .chartXSelection(value: $hoveredAge)
        .chartXScale(domain: min(current, shownAge - 1)...shownAge)
        .chartYAxis {
            AxisMarks { value in
                AxisGridLine().foregroundStyle(Color.secondary.opacity(0.2))
                AxisValueLabel {
                    if let number = value.as(Double.self) { Text(short(number)) }
                }
            }
        }
        .chartXAxis {
            AxisMarks { value in
                AxisGridLine().foregroundStyle(Color.secondary.opacity(0.12))
                AxisValueLabel {
                    if let age = value.as(Int.self) { Text("Age \(age)") }
                }
            }
        }
        .frame(height: 280)
    }

    private var comparison: some View {
        let age = min(max(hoveredAge ?? shownAge, life.currentAge ?? 0), lastAge)
        return Grid(alignment: .trailing, horizontalSpacing: 24, verticalSpacing: 7) {
            GridRow {
                Text("At age \(age)\(inTodaysDollars ? ", in today's dollars" : ", in future dollars")")
                    .gridColumnAlignment(.leading)
                    .frame(width: 220, alignment: .leading)
                Text("Bad luck").help("Markets do worse than this 1 time in 10")
                Text("Steady growth").help("The same growth every year, as in a spreadsheet")
                Text("Good luck").help("Markets do better than this 1 time in 10")
                Text("Home, not included").help("What a home bought on this path is worth at that age")
                Text("Money lasts to \(lastAge)")
                    .help("How many of 5,000 made-up market histories never run out of money")
                Text("Leaves the goal")
                    .help("How many never run out and also end with the amount you want to leave behind, home included")
                Text("If growth is 2 points lower").help("The chance that money lasts, if markets return 2 points a year less than you assume")
            }
            .font(.caption)
            .foregroundStyle(.secondary)
            ForEach(life.paths) { path in
                let year = path.years.first { $0.age == age }
                GridRow {
                    HStack(spacing: 10) {
                        Button {
                            hidden.formSymmetricDifference([path.name])
                        } label: {
                            RoundedRectangle(cornerRadius: 3).fill(color(path.name)).frame(width: 14, height: 14)
                        }
                        .buttonStyle(.plain)
                        .help("Hide or show this line")
                        Text(path.name).lineLimit(1).fontWeight(path.name == focus?.name ? .semibold : .regular)
                    }
                    Text(year.map { short(Double(low($0)) / 100) } ?? "–").foregroundStyle(.secondary)
                    Text(year.map { short(Double(worth($0)) / 100) } ?? "–").fontWeight(.semibold)
                    Text(year.map { short(Double(high($0)) / 100) } ?? "–").foregroundStyle(.secondary)
                    Text(year.flatMap { $0.assets > 0 ? short(Double(assets($0)) / 100) : nil } ?? "")
                        .foregroundStyle(.secondary)
                    Text(path.years.last.map { chance($0.lasts) } ?? "–")
                        .fontWeight(.semibold)
                        .foregroundStyle(chanceColor(path.years.last?.lasts ?? 0))
                    if path.goal > 0 {
                        Text("\(chance(path.leaves)) leave \(short(Double(inTodaysDollars ? path.goalToday : path.goal) / 100))")
                            .foregroundStyle(chanceColor(path.leaves))
                    } else {
                        Text("no goal set").font(.callout).foregroundStyle(.tertiary)
                    }
                    Text(chance(path.lastsIfSlower)).foregroundStyle(chanceColor(path.lastsIfSlower))
                }
                .opacity(hidden.contains(path.name) ? 0.3 : 1)
                .contentShape(Rectangle())
                .onTapGesture { focused = path.name }
                .help("Click to shade this path's range of luck, and to see its market histories below")
            }
        }
        .font(.title3)
        .monospacedDigit()
    }

    private var matrix: some View {
        let paths = Array(life.paths.dropFirst())
        return VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 12) {
                Text("Decisions").font(.title2).fontWeight(.semibold)
                Spacer()
                Menu("Add a decision") {
                    ForEach(life.templates, id: \.self) { template in
                        Button(template) { if let name = store.addDecision(template) { editing = name } }
                    }
                }
                .fixedSize()
                .help("Pick the closest kind; everything about it can be changed")
                Button("Add a path") { if let name = store.addPath() { focused = name } }
                    .help("A path is a set of decisions, compared with the others above")
            }
            Grid(alignment: .center, horizontalSpacing: 24, verticalSpacing: 8) {
                GridRow {
                    Text("Tick what happens on each path").gridColumnAlignment(.leading)
                    Text("Ages")
                    ForEach(paths) { path in
                        Menu {
                            Button("Rename…") {
                                newName = path.name
                                renaming = path.name
                            }
                            Button("Delete", role: .destructive) { store.deleteLife("path", path.name) }
                        } label: {
                            Text(path.name)
                        }
                        .menuStyle(.borderlessButton)
                        .fixedSize()
                        .help("Rename or delete this path")
                    }
                }
                .font(.callout)
                .foregroundStyle(.secondary)
                ForEach(life.decisions) { decision in
                    GridRow {
                        Button {
                            editing = decision.name
                        } label: {
                            Text(decision.name).fontWeight(editing == decision.name ? .semibold : .regular)
                        }
                        .buttonStyle(.plain)
                        .help("Click to change this decision below")
                        Text(ages(decision)).foregroundStyle(.secondary)
                        ForEach(paths) { path in
                            let isOn = path.decisions.contains(decision.name)
                            Button {
                                store.setLife("path", path.name, "decision:\(decision.name)", isOn ? "" : "1")
                            } label: {
                                Image(systemName: isOn ? "checkmark.square.fill" : "square")
                                    .foregroundStyle(isOn ? color(path.name) : Color.secondary)
                                    .font(.title3)
                            }
                            .buttonStyle(.plain)
                            .help(isOn ? "Take this out of \(path.name)" : "Add this to \(path.name)")
                        }
                    }
                }
            }
            .alert("Rename path", isPresented: Binding(get: { renaming != nil }, set: { if !$0 { renaming = nil } })) {
                TextField("Name", text: $newName)
                Button("Cancel", role: .cancel) {}
                Button("Rename") {
                    if let old = renaming, !newName.isEmpty, old != newName { _ = store.renameLife("path", old, to: newName) }
                }
            }
        }
    }

    private func ages(_ decision: Decision) -> String {
        let from = decision.fromAge.map(String.init) ?? "now"
        return decision.untilAge.map { "\(from) to \($0)" } ?? "from \(from)"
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
        for prefix in ["set:", "add:"] where item.hasPrefix(prefix) { return String(item.dropFirst(4)) }
        return item
    }

    private func title(_ item: String) -> String {
        let name = target(item)
        switch name {
        case "pay": return "Take-home pay"
        case "retirement": return "401(k) and other plans"
        case "growth": return "Yearly growth"
        case "volatility": return "Typical yearly swing"
        case "leave": return "Money to leave behind"
        case "one_off": return "One-off amount"
        case "asset_price": return "Home price today"
        case "asset_growth": return "Home price growth"
        default: return name.hasPrefix("expense:") ? String(name.dropFirst(8)) : name
        }
    }

    private func unit(_ item: String) -> Unit {
        ["growth", "volatility", "asset_growth"].contains(target(item)) ? .percent : .dollars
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
            Text(name).gridColumnAlignment(.leading)
            EditCell(text: written(life.value(item), unit), prompt: prompt, width: 130) {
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
                    Text(left < 0 ? "Short by" : "Left to invest").fontWeight(.semibold)
                    Text(Format.dollars(abs(left) / 12))
                    Text(Format.dollars(abs(left)))
                }
                .foregroundStyle(left < 0 ? Palette.critical : Palette.good)
                baseMoney("retirement")
            }
            Grid(alignment: .trailing, horizontalSpacing: 16, verticalSpacing: 6) {
                if life.birthDate.isEmpty {
                    baseField("Current age", "current_age", .age, prompt: "", help: "Add your date of birth at the top and this fills itself in")
                }
                baseField("Plan to age", "end_age", .age, prompt: "90", help: "Money has to last until here")
                baseField("Money to leave behind", "leave", .dollars, prompt: "none", help: "What should be left at the end on every path, in today's money. To count it only where you have kids, put it in that decision instead")
                baseField("Starting amount", "start", .dollars, prompt: Format.dollars(life.today), help: "Leave it empty to follow today's net worth from the yearly review")
                baseField("Yearly growth", "growth", .percent, help: "Investment growth before tax and before inflation")
                baseField("Typical yearly swing", "volatility", .percent, help: "How far a normal year lands from the average. About 16% for a fund of large US stocks, less with bonds")
                baseField("Growth lost to tax", "tax_drag", .percent, help: "The part of growth that goes to tax")
                baseField("Pay rises", "pay_growth", .percent, help: "How much pay and retirement contributions go up each year")
                baseField("Inflation", "inflation", .percent, help: "How much expenses go up each year, and what today's dollars takes out")
            }
            Spacer(minLength: 0)
        }
        .monospacedDigit()
    }

    private func addChange(_ decision: Decision) -> some View {
        let expenses = Set((life.base + life.decisions.flatMap(\.effects)).map { target($0.item) })
            .filter { $0.hasPrefix("expense:") }.sorted()
        let targets = ["pay", "retirement"] + expenses + ["leave", "growth", "volatility"]
        let used = Set(decision.effects.map(\.item))
        return Menu("Add a change") {
            Menu("Becomes") {
                ForEach(targets.filter { !used.contains("set:\($0)") }, id: \.self) { name in
                    Button(title(name)) {
                        store.setLife("decision", decision.name, "set:\(name)", written(life.value(name) ?? 0, unit(name)))
                    }
                }
            }
            Menu("Goes up or down by") {
                ForEach(targets.filter { !used.contains("add:\($0)") }, id: \.self) { name in
                    Button(title(name)) { store.setLife("decision", decision.name, "add:\(name)", "0") }
                }
            }
            Divider()
            ForEach(["one_off", "asset_price", "asset_growth"].filter { !used.contains($0) }, id: \.self) { name in
                Button(title(name)) { store.setLife("decision", decision.name, name, "0") }
            }
        }
        .fixedSize()
        .help("Choose what this decision changes")
    }

    private func decisionEditor(_ decision: Decision) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 12) {
                Text("Name").foregroundStyle(.secondary)
                EditCell(text: decision.name, width: 220, alignment: .leading) { name in
                    if !name.isEmpty, store.renameLife("decision", decision.name, to: name) { editing = name }
                }
                Text("From age").foregroundStyle(.secondary)
                EditCell(text: written(decision.fromAge, .age), prompt: "now", width: 60) {
                    store.setLife("decision", decision.name, "from_age", $0)
                }
                Text("until").foregroundStyle(.secondary)
                EditCell(text: written(decision.untilAge, .age), prompt: "for good", width: 80) {
                    store.setLife("decision", decision.name, "until_age", $0)
                }
                .help("The changes stop at this age. Empty means they stay")
                Button("Delete…") { isDeleting = true }
                    .help("Remove this decision from every path")
                    .confirmationDialog("Delete “\(decision.name)” from every path?", isPresented: $isDeleting) {
                        Button("Delete", role: .destructive) {
                            store.deleteLife("decision", decision.name)
                            editing = ""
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
                        Text(effect.item.hasPrefix("set:") ? "becomes" : effect.item.hasPrefix("add:") ? "changes by" : "")
                            .foregroundStyle(.secondary)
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

    private var editor: some View {
        let decision = life.decisions.first { $0.name == editing }
        return VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 12) {
                Text("Edit").font(.title2).fontWeight(.semibold)
                Picker("Edit", selection: Binding(get: { decision?.name ?? "" }, set: { editing = $0 })) {
                    Text("Life as it is now").tag("")
                    Divider()
                    ForEach(life.decisions) { Text($0.name).tag($0.name) }
                }
                .labelsHidden()
                .fixedSize()
                .help("Your life now is shared by every path")
            }
            if let decision {
                decisionEditor(decision).id(decision.name)
            } else {
                baseEditor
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
        Button(life.birthDate.isEmpty ? "Add date of birth…" : "Age \(life.currentAge ?? 0)") {
            birth = LifeScreen.isoDay.date(from: life.birthDate)
                ?? Calendar.current.date(byAdding: .year, value: -(life.currentAge ?? 25), to: Date()) ?? Date()
            isAskingBirth = true
        }
        .help("Your date of birth sets your current age. It stays on this Mac")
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

    private func yearByYear(_ path: LifePath) -> some View {
        DisclosureGroup("\(path.name), year by year", isExpanded: $showsYears) {
            Grid(alignment: .trailing, horizontalSpacing: 32, verticalSpacing: 5) {
                GridRow {
                    Text("Age")
                    Text("Invested")
                    Text("Bad luck")
                    Text("Steady growth")
                    Text("Good luck")
                    Text("Home")
                    Text("Money has lasted")
                }
                .font(.caption)
                .foregroundStyle(.secondary)
                ForEach(path.years) { year in
                    GridRow {
                        Text("\(year.age)")
                        Text(Format.dollars(invested(year)))
                            .foregroundStyle(year.invested < 0 ? Palette.critical : .secondary)
                        Text(Format.dollars(low(year))).foregroundStyle(.secondary)
                        Text(Format.dollars(worth(year)))
                        Text(Format.dollars(high(year))).foregroundStyle(.secondary)
                        Text(year.assets > 0 ? Format.dollars(assets(year)) : "").foregroundStyle(.secondary)
                        Text(chance(year.lasts)).foregroundStyle(.secondary)
                    }
                }
            }
            .monospacedDigit()
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.top, 8)
        }
    }

    private var workings: some View {
        DisclosureGroup("How this is worked out", isExpanded: $showsWorkings) {
            Text(
                "Every path starts from your life as it is now and applies its decisions at the ages you gave. Each year, "
                    + "net worth grows by the yearly growth after tax, then pay and retirement plans go in and expenses "
                    + "come out. Pay rises with pay rises, expenses with inflation. A home's price comes out when it is "
                    + "bought, and its value is shown separately.\n\nMarkets do not grow evenly, and a crash just after you "
                    + "stop earning hurts far more than one early on. So each path also runs through 5,000 made-up "
                    + "market histories with good years, bad years and crashes. Bad luck is what 1 in 10 of them fall "
                    + "below, good luck is what 1 in 10 beat, and “money lasts” is how many never run out. Every path "
                    + "meets the same histories, so differences come from the decisions.\n\nMoney to leave behind is a goal for "
                    + "the last age, in today's dollars. It is met when a simulation never runs out and ends with at least "
                    + "that much, counting a home. It still counts after a decision's other changes end.\n\nThe chances are only as good as "
                    + "the growth and swings you assume, which is why the last column tries growth 2 points lower. They "
                    + "leave out losing a job, big medical bills, high inflation, and tax on selling, "
                    + "on retirement withdrawals or on an inheritance."
            )
            .foregroundStyle(.secondary)
            .frame(maxWidth: 680, alignment: .leading)
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.top, 8)
        }
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 20) {
                HStack(spacing: 16) {
                    Text("What if").font(.title2).fontWeight(.semibold)
                    Spacer()
                    birthday
                    Toggle("In today's dollars", isOn: $inTodaysDollars)
                        .toggleStyle(.switch)
                        .help("Take out inflation, so future amounts can be compared with prices now")
                    Picker("Show to age", selection: Binding(get: { shownAge }, set: { toAge = $0 })) {
                        ForEach(ageChoices, id: \.self) { Text("To age \($0)").tag($0) }
                    }
                    .labelsHidden()
                    .fixedSize()
                    .help("How far ahead the chart goes")
                }
                if life.currentAge == nil {
                    Text("Add your date of birth to see how your net worth could grow.").foregroundStyle(.secondary)
                } else {
                    chart
                    comparison
                    if let focus, !focus.years.isEmpty {
                        Divider()
                        LuckView(
                            path: focus, names: life.paths.map(\.name), color: color(focus.name),
                            inTodaysDollars: inTodaysDollars
                        ) { focused = $0 }
                    }
                }
                Divider()
                matrix
                Divider()
                editor
                if let focus, !focus.years.isEmpty { yearByYear(focus) }
                workings
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
