import SwiftUI

struct KidCostControls: View {
    let edit: DecisionEdit
    let row: BudgetRow

    private static let kinds = [
        "kids_tuition": [("Public", 0), ("With a tutor", 6_000), ("Religious", 11_000), ("Private", 70_000)],
        "kids_college": [("In state", 31_000), ("Out of state", 51_000), ("Private", 65_500)],
    ]

    private func choose(_ cost: Int) {
        guard let entry = row.entry, cost * 100 != entry.value else { return }
        edit.set(entry.item, cost * 100 == entry.fallback ? "" : String(cost))
    }

    var body: some View {
        if let kinds = KidCostControls.kinds[row.id] {
            Menu(kinds.first { $0.1 * 100 == row.entry?.value }?.0 ?? "My own") {
                ForEach(kinds, id: \.1) { kind in
                    Button("\(kind.0), \(Format.dollars(kind.1 * 100)) a year") { choose(kind.1) }
                }
            }
            .menuStyle(.borderlessButton)
            .fixedSize()
            .help("Fills in a typical yearly cost for each kid. Type over it for a school you have in mind")
            .padding(.leading, 8)
        }
    }
}
