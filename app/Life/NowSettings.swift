import SwiftUI

struct NowSettings: View {
    let life: Life
    let store: Store
    @Binding var showsDetails: Bool

    private func baseField(_ name: String, _ item: String, _ unit: LifeUnit, prompt: String? = nil, about: String) -> some View {
        GridRow {
            InfoLabel(title: name, detail: about)
            AmountField(entry: life.entry(item), unit: unit, prompt: prompt) { store.setLife("base", "", item, $0) }
        }
    }

    @ViewBuilder private var details: some View {
        GridRow {
            InfoLabel(
                title: "Inflation",
                detail: "Pay, 401(k) and costs all rise by this much each year, so your pay keeps up with prices but never gets ahead. For a real raise, add a decision.\n\nEverything is shown in today's money, so this mostly matters for a mortgage, which gets easier to pay as prices rise.")
            AmountField(entry: life.entry("raise"), unit: .percent) { store.setLife("base", "", "raise", $0) }
        }
        baseField("I put into my 401(k)", "own_401k", .percent, about: life.ownShare)
        baseField("Company adds", "match_401k", .percent, about: life.companyShare)
        GridRow {
            InfoLabel(
                title: "Taxes filed as",
                detail: "Married means one joint return, with the pay here as the only income. It applies to every job in the plan. To marry later, use Add a decision, then Get married.")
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
        about: "People tend to spend more as they earn more. While you're working, your costs rise this much a year on top of inflation. At 1%, a $1,000 cost becomes about $1,220 after 20 years. A cost that a decision sets starts creeping from that age. It stops when you stop working, and leaves out the mortgage, daycare, school and college. Type 0 for none.")
    }

    var body: some View {
        Grid(alignment: .trailing, horizontalSpacing: 16, verticalSpacing: 6) {
            GridRow {
                InfoLabel(title: "Date of birth", detail: "Sets your age today. To try a different age, type one next to What I do now.").gridColumnAlignment(.leading)
                BirthdayButton(life: life, store: store)
            }
            baseField("Look ahead to age", "end_age", .age,
                about: "The last age on the chart. It doesn't change your plan, only how much of it you see. The retirement answer always checks to 95 or later.")
            baseField("Starting amount", "start", .dollars, prompt: Format.dollars(life.today),
                about: "What you have today. By default it follows your net worth in this app.")
            GridRow {
                HStack(spacing: 6) {
                    InfoLabel(
                        title: "Investments grow",
                        detail: "How much your investments grow in a typical year, before tax, with inflation included. Yours is \(LifeText.percent((life.value("growth") ?? 0) - life.inflation)) after inflation.\n\n"
                            + "Your mix suggests \(LifeText.percent(life.mixGrowth)): \(life.stocksPercent)% in stocks at 7.5% a year, which is about what big banks forecast, and the other \(100 - life.stocksPercent)% at 4%. US stocks have done better than that in the past, closer to 10%, but no one can promise it again.\n\n"
                            + "This matters more than any other number here. One point less over 40 years can cut the result by a third.")
                    BetMark(kind: .market)
                }
                AmountField(entry: life.entry("growth"), unit: .percent) { store.setLife("base", "", "growth", $0) }
            }
            GridRow {
                HStack(spacing: 6) {
                    Spacer(minLength: 0)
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
            if showsDetails { details }
        }
    }
}
