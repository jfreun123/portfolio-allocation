import SwiftUI

struct KidsPart: View {
    let life: Life
    let edit: DecisionEdit

    private static let schools = [("Public", 0), ("Public with a tutor", 6_000), ("Religious", 11_000), ("Private", 70_000)]
    private static let colleges = [("Public, in state", 31_000), ("Public, out of state", 51_000), ("Private", 65_500)]

    private func line(_ entry: LifeValue, _ name: String, _ when: String, _ ages: String, _ kinds: [(String, Int)] = []) -> some View {
        GridRow {
            Text(name)
            if kinds.isEmpty {
                MonthlyField(entry: entry) { edit.set(entry.item, $0) }
                Text("a month")
            } else {
                AmountField(entry: entry, unit: .dollars, width: 100) { edit.set(entry.item, $0) }
                Text("a year")
            }
            if kinds.isEmpty {
                Text(when).foregroundStyle(.secondary)
            } else {
                KidCostPicker(edit: edit, entry: entry, name: name, kinds: kinds)
            }
            Text(ages).foregroundStyle(.secondary)
            RemoveButton(name.lowercased()) { edit.drop([entry.item]) }
        }
    }

    var body: some View {
        let from = life.start(edit.decision)
        return VStack(alignment: .leading, spacing: 7) {
            HStack(spacing: 8) {
                Text("Cost per kid, in today's dollars").fontWeight(.semibold)
                Text("(two kids, born two years apart)").foregroundStyle(.secondary)
            }
            Grid(alignment: .leading, horizontalSpacing: 12, verticalSpacing: 7) {
                if let daycare = edit.decision.effect("kids_daycare") {
                    line(daycare, "Daycare", "until each is 4", "you're \(from) to \(from + 5)")
                }
                if let tuition = edit.decision.effect("kids_tuition") {
                    line(tuition, "School", "from 4 to 17", "you're \(from + 4) to \(from + 19)", KidsPart.schools)
                }
                if let school = edit.decision.effect("kids_school") {
                    line(school, "After-school and camps", "from 4 to 17", "you're \(from + 4) to \(from + 19)")
                }
                if let college = edit.decision.effect("kids_college") {
                    line(college, "College", "for four years, from 18", "you're \(from + 18) to \(from + 23)", KidsPart.colleges)
                }
            }
        }
    }
}

private struct KidCostPicker: View {
    let edit: DecisionEdit
    let entry: LifeValue
    let name: String
    let kinds: [(String, Int)]

    private static let ownAmount = -1

    var body: some View {
        let known = kinds.first { $0.1 * 100 == entry.value }?.1
        return Picker(
            name,
            selection: Binding(
                get: { known ?? KidCostPicker.ownAmount },
                set: { cost in
                    guard cost != KidCostPicker.ownAmount, cost != known else { return }
                    edit.set(entry.item, cost * 100 == entry.fallback ? "" : String(cost))
                })
        ) {
            ForEach(kinds, id: \.1) { kind in Text(kind.0).tag(kind.1) }
            if known == nil { Text("My own amount").tag(KidCostPicker.ownAmount) }
        }
        .labelsHidden()
        .frame(width: 170, height: 22)
        .help("Fills in a typical yearly cost for each kid. Type over it for a school you have in mind")
    }
}
