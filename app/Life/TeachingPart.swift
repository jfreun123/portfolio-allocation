import SwiftUI

struct TeachingPart: View {
    let life: Life
    let edit: DecisionEdit

    private var decision: Decision { edit.decision }
    private var rises: Bool { (decision.value("pay_steps") ?? 0) != 0 }

    private var pensionNote: String {
        guard let from = decision.pensionFrom else { return "None yet. It takes 5 years of teaching, and an age you stop" }
        return "a year from \(from), before tax. It loses value after that"
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 8) {
                Text("Pay")
                Picker("Pay", selection: Binding(get: { rises }, set: { if $0 != rises { edit.set("pay_steps", $0 ? "" : "0") } })) {
                    Text("rises with experience").tag(true)
                    Text("only keeps up with prices").tag(false)
                }
                .labelsHidden()
                .fixedSize()
                if rises { Text("up 76% after 22 years, by the union's schedule").foregroundStyle(.secondary) }
            }
            HStack(spacing: 8) {
                InfoLabel(
                    title: "Pension",
                    detail: "A sixtieth of your last three years' pay for each year you teach. At 20 years it's 35%, then 2% more for each year after.\n\n"
                        + "It's worked out in today's money. If you stop before 63 it waits until then, and shrinks while prices rise. Once it starts, only the first $18,000 goes up, by half of inflation.\n\n"
                        + "Your budget shows it after federal tax. New York doesn't tax it. Type an amount to use your own.")
                AmountField(entry: decision.effect("pension"), unit: .dollars, width: 104) { edit.set("pension", $0) }
                Text(pensionNote).foregroundStyle(.secondary)
            }
        }
    }
}
