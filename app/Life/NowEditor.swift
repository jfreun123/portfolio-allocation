import SwiftUI

struct NowEditor: View {
    let life: Life
    let store: Store
    @Binding var showsDetails: Bool

    private var totalPay: some View {
        TotalPayRow(
            entry: life.entry("comp"),
            detail: "Everything you're paid in a year before tax, bonus included. Take-home pay and the 401(k) are worked out from it. "
                + (life.pay.isGiven ? "" : "The grey figure is worked back from your take-home pay. ") + "\n\n" + life.pay.breakdown
        ) { store.setLife("base", "", [("comp", $0), ("pay", ""), ("retirement", "")]) }
    }

    private var retirement: BudgetRow {
        BudgetRow(
            id: "retirement", title: "Into 401(k) plans", now: life.value("retirement") ?? 0, isTypedYearly: true, entry: life.entry("retirement"),
            owner: .base)
    }

    var body: some View {
        HStack(alignment: .top, spacing: 24) {
            VStack(alignment: .leading, spacing: 10) {
                Text("Budget now, in today's dollars").fontWeight(.semibold)
                BudgetTable(
                    budget: .today(life, contents: Ynab.savedContents), creep: 0, header: AnyView(totalPay), retirement: retirement,
                    addCost: { store.setLife("base", "", "expense:\($0)", "") },
                    remove: { store.setLife("default", "", $0.id, "") }, save: store.saveCost, open: { _ in })
            }
            NowSettings(life: life, store: store, showsDetails: $showsDetails)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .monospacedDigit()
    }
}
