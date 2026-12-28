import SwiftUI

struct FixList: View {
    let life: Life
    let store: Store

    private func field(_ item: String, _ unit: LifeUnit, width: CGFloat = 66) -> some View {
        AmountField(entry: life.entry(item), unit: unit, width: width) { store.setLife("base", "", item, $0) }
    }

    private var rent: some View {
        MonthlyField(entry: life.entry("plan_b_rent"), width: 76) { store.setLife("base", "", "plan_b_rent", $0) }
    }

    private func age(_ age: Int) -> some View { Text("at \(age)").foregroundStyle(.secondary) }

    private var partnerStops: Int? { life.path.compactMap { $0.value("partner_until") }.max() }
    private var leaves: Bool { life.path.contains { ($0.value("leave") ?? 0) > 0 } }
    private func cheaperFees(_ home: Decision) -> Int? {
        guard let fees = home.value(LifeItem.rent), let price = home.value("asset_price"), let cheaper = life.value("plan_b_home_price"), price > 0, cheaper != price else { return nil }
        return Int((Double(fees) * Double(cheaper) / Double(price)).rounded())
    }

    @ViewBuilder private func fix(_ item: String, effect: ((Fix) -> (text: String, isGood: Bool))? = nil, @ViewBuilder _ label: () -> some View) -> some View {
        if let fix = life.fixes.first(where: { $0.item == item }) {
            let told = effect?(fix)
            TickRow(
                isTicked: life.isOn(item), color: .accentColor, effect: told?.text ?? life.change(from: fix.without, to: fix.with),
                effectColor: told.map { $0.isGood ? Palette.good : Palette.critical } ?? life.color(of: fix.with, against: fix.without), whyMoot: life.whyMoot(fix)
            ) {
                store.setLife("base", "", life.ticking(fix))
            } label: {
                label()
            }
            .anchored(item)
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            TickHeading(title: "What you'd do about it", trailing: life.retiring == nil ? "With the rest you ticked" : "With the rest you ticked, you'd retire")
            if let retiring = life.retiring {
                fix("plan_b_retire", effect: life.retiringThen) {
                    Text("Retire at")
                    field("plan_b_retire_age", .age, width: 40)
                    Text("not \(life.start(retiring))")
                    if let earliest = life.withPlanB.earliest {
                        Text(life.jobSkipped(retiringAt: earliest).map { "\(earliest) works, without “\($0)”" } ?? "\(earliest) is the first that works").foregroundStyle(.secondary)
                        Button("Use \(earliest)") { store.setLife("base", "", [("plan_b_retire_age", String(earliest)), ("plan_b_retire", "1")]) }
                            .buttonStyle(.link)
                            .disabled(life.isOn("plan_b_retire") && life.value("plan_b_retire_age") == earliest)
                    }
                }
                .help("The boxes and tables here follow this age. Your plan keeps its own")
            }
            fix("plan_b_spend_less") {
                Text("Spend")
                field("plan_b_spending", .percent)
                Text("less, except on housing and kids")
            }
            fix("plan_b_spend_more") {
                Text("Spend")
                field("plan_b_spending_more", .percent)
                Text("more, except on housing and kids")
            }
            if leaves {
                fix("plan_b_leave_less") {
                    Text("Leave only")
                    field("plan_b_leave", .dollars, width: 100)
                    Text("behind")
                }
            }
            if let partnerStops {
                fix("plan_b_partner_works") {
                    Text("Your partner works until you're")
                    field("plan_b_partner_until", .age, width: 40)
                    Text("not \(partnerStops)")
                }
            }
            if !life.path.contains(where: \.ownsHome) {
                fix("plan_b_cap_rent") {
                    Text("Rent for up to")
                    rent
                    Text("a month today")
                    Text(life.rentRises).foregroundStyle(.secondary)
                }
                .help("In today's money, \(life.rentRises). Lowers every rent in your plan that's above this, such as when you marry, have kids or retire. Lower rents stay as they are")
            }
            if let home = life.homeAhead {
                fix("plan_b_early_home") {
                    Text("“\(home.name)”")
                    field("plan_b_home_early", .age, width: 40)
                    Text("years earlier")
                    age(max(life.start(home) - (life.value("plan_b_home_early") ?? 0), life.firstAge))
                }
                .help("You stop renting then, and pay what's due up front from what you've saved by that age")
                fix("plan_b_wait_home") {
                    Text("“\(home.name)”")
                    field("plan_b_home_wait", .age, width: 40)
                    Text("years later")
                    age(life.start(home) + (life.value("plan_b_home_wait") ?? 0))
                }
                .help("You keep renting until then, for the rent in your plan")
                fix("plan_b_cheaper_home") {
                    Text("“\(home.name)” for")
                    field("plan_b_home_price", .dollars, width: 100)
                    Text("not \(LifeText.short(life.homePriceAhead(home)))")
                    if let fees = cheaperFees(home) { Text("taxes and fees \(LifeText.short(fees))").foregroundStyle(.secondary) }
                }
                fix("plan_b_skip_home") {
                    Text("Skip “\(home.name)” and rent for")
                    rent
                    Text("a month today")
                }
                .help("The rent is in today's money, \(life.rentRises). Only counts if you haven't bought it by then. Starts from the rent you'd be paying just before you buy")
            }
        }
    }
}
