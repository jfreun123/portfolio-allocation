import SwiftUI

struct NowSettings: View {
    let life: Life
    let store: Store

    private func baseField(_ name: String, _ item: String, _ unit: LifeUnit, prompt: String? = nil, about: String) -> some View {
        GridRow {
            InfoLabel(title: name, detail: about).gridColumnAlignment(.leading)
            AmountField(entry: life.entry(item), unit: unit, prompt: prompt) { store.setLife("base", "", item, $0) }
        }
    }

    private func section(_ title: String, _ about: String) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(.headline)
            Text(about).font(.callout).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                .frame(minHeight: 32, alignment: .top)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding(.bottom, 4)
    }

    private func grid(@ViewBuilder _ rows: () -> some View) -> some View {
        Grid(alignment: .trailing, horizontalSpacing: 16, verticalSpacing: 8) { rows() }
    }

    @ViewBuilder private var bets: some View {
        GridRow {
            InfoLabel(
                title: "Investments grow",
                detail: "How much your investments grow in a typical year, before tax, with inflation included. Yours is \(LifeText.percent((life.value("growth") ?? 0) - life.inflation)) after inflation.\n\n"
                    + "Your mix suggests \(LifeText.percent(life.mixGrowth)): \(life.stocksPercent)% in stocks at 7.5% a year, which is about what big banks forecast, and the other \(100 - life.stocksPercent)% at 4%. US stocks have done better than that in the past, closer to 10%, but no one can promise it again.\n\n"
                    + "This matters more than any other number here. One point less over 40 years can cut the result by a third.")
            AmountField(entry: life.entry("growth"), unit: .percent) { store.setLife("base", "", "growth", $0) }
        }
        GridRow {
            Color.clear.frame(width: 190, height: 1)
            HStack(spacing: 6) {
                Text(life.entry("growth")?.isTyped != true ? "From your mix, \(life.stocksPercent)% stocks" : "Your mix suggests")
                if life.entry("growth")?.isTyped == true {
                    Button(LifeText.percent(life.mixGrowth)) { store.setLife("base", "", "growth", "") }
                        .buttonStyle(.link)
                        .help("Use this instead. It follows your mix, \(life.stocksPercent)% stocks, as it changes")
                }
            }
            .font(.caption)
            .foregroundStyle(.secondary)
            .frame(height: 16)
            .fixedSize()
            .frame(width: 104, alignment: .trailing)
        }
        GridRow {
            InfoLabel(
                title: "Inflation",
                detail: "Pay, 401(k) and costs all rise by this much each year, so your pay keeps up with prices but never gets ahead. For a real raise, add a decision.\n\nEverything is shown in today's money, so this mostly matters for a mortgage, which gets easier to pay as prices rise.")
            AmountField(entry: life.entry("raise"), unit: .percent) { store.setLife("base", "", "raise", $0) }
        }
        baseField("Spending creeps up", "creep", .percent,
        about: "People tend to spend more as they earn more. While you're working, your costs rise this much a year on top of inflation. At 1%, a $1,000 cost becomes about $1,220 after 20 years. A cost that a decision sets starts creeping from that age. It stops when you stop working, and leaves out the mortgage, daycare, school and college. Type 0 for none.")
    }

    @ViewBuilder private var facts: some View {
        GridRow {
            InfoLabel(title: "Date of birth", detail: "Sets your age today. To try a different age, type one next to Starting expenses.").frame(width: 190, alignment: .leading)
            BirthdayButton(life: life, store: store)
        }
        baseField("Look ahead to age", "end_age", .age,
            about: "The last age on the chart. It doesn't change your plan, only how much of it you see. The retirement answer always checks to 95 or later.")
        baseField("Starting amount", "start", .dollars, prompt: Format.dollars(life.today),
            about: "What you have today. By default it follows your net worth in this app.")
        baseField("I put into my 401(k)", "own_401k", .percent, about: life.ownShare)
        baseField("Company adds", "match_401k", .percent, about: life.companyShare)
        GridRow {
            InfoLabel(
                title: "Taxes filed as",
                detail: "Married means one joint return, with the pay here as the only income. It applies to every job in the plan. To marry later, use Add a decision, then Get married.")
            Picker(
                "Taxes filed as",
                selection: Binding(
                    get: { life.isOn("married") },
                    set: { store.setLife("base", "", "married", $0 ? "1" : "") })
            ) {
                Text("single").tag(false)
                Text("married").tag(true)
            }
            .labelsHidden()
            .frame(width: 104)
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            SideBySide(minWidth: 320, spacing: 32) {
                section("What you're betting on", "Nobody controls these. “What could change it” tries worse and better ones.")
                grid { bets }
            } trailing: {
                section("Where you start", "These are yours to set.")
                grid { facts }
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .monospacedDigit()
    }
}
