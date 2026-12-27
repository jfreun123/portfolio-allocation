import SwiftUI

extension Decision {
    var kidsCount: Int { value("kids_count") ?? 2 }
    var kidsApart: Int { value("kids_apart") ?? 2 }

    func yearsRaising(count: Int, apart: Int) -> Int { apart * (count - 1) + 22 }
}

struct KidsPart: View {
    let edit: DecisionEdit

    private var decision: Decision { edit.decision }

    private func save(_ item: String, _ entered: String) {
        let chosen = Int(entered) ?? decision.effect(item)?.fallback ?? 2
        let count = item == "kids_count" ? chosen : decision.kidsCount
        let apart = item == "kids_apart" ? chosen : decision.kidsApart
        var values = [(item: item, value: entered)]
        if let lasts = decision.forYears {
            let longer = decision.yearsRaising(count: count, apart: apart) - decision.yearsRaising(count: decision.kidsCount, apart: decision.kidsApart)
            if longer != 0 { values.append(("for_years", String(max(lasts + longer, 1)))) }
        }
        edit.store.setLife("decision", decision.name, values)
    }

    var body: some View {
        HStack(spacing: 8) {
            AmountField(entry: decision.effect("kids_count"), unit: .age, width: 44) { save("kids_count", $0) }
                .help("From 1 to 8. Costs you haven't typed follow, and so does how long this lasts")
            Text(decision.kidsCount == 1 ? "kid" : "kids, born")
            if decision.kidsCount > 1 {
                AmountField(entry: decision.effect("kids_apart"), unit: .age, width: 44) { save("kids_apart", $0) }
                    .help("Years between one kid and the next. Type 0 for twins")
                Text(decision.kidsApart == 1 ? "year apart" : "years apart")
            }
        }
    }
}
