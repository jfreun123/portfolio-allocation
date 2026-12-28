import SwiftUI

struct BetsTable: View {
    let life: Life
    let store: Store
    @AppStorage("showsAllWrong") private var showsAllWrong = false
    @AppStorage("showsAllRight") private var showsAllRight = false
    @State private var wrongRanked: [String]
    @State private var rightRanked: [String]
    @State private var kept: Set<String>

    private static let mostWrong = 11
    private static let mostRight = 4

    init(life: Life, store: Store) {
        self.life = life
        self.store = store
        _wrongRanked = State(initialValue: life.ranked(isGood: false))
        _rightRanked = State(initialValue: life.ranked(isGood: true))
        _kept = State(initialValue: BetsTable.ticked(life))
    }

    private static func ticked(_ life: Life) -> Set<String> { Set(life.setbacks.filter(\.isTicked).map(\.bet)) }

    private var effect: String { life.retiring == nil ? "On its own" : "On its own, you'd retire" }

    private var tickedItems: [String] { (life.setbacks.map(\.item) + life.fixes.map(\.item)).filter(life.isOn) }

    private func shown(_ ranking: [String], isGood: Bool, most: Int, showsAll: Bool) -> [Setback] {
        let known = life.setbacks.filter { $0.isGood == isGood }
        let order = ranking.filter { bet in known.contains { $0.bet == bet } } + known.map(\.bet).filter { !ranking.contains($0) }
        return order.enumerated().compactMap { place, bet in
            known.first { $0.bet == bet && (showsAll || place < most || $0.isTicked || kept.contains(bet)) }
        }
    }

    private func bets(_ title: String, _ ranking: [String], isGood: Bool, most: Int, showsAll: Binding<Bool>) -> some View {
        let listed = shown(ranking, isGood: isGood, most: most, showsAll: showsAll.wrappedValue)
        let hidden = life.setbacks.filter { $0.isGood == isGood }.count - listed.count
        return VStack(alignment: .leading, spacing: 2) {
            TickHeading(title: title, trailing: effect)
            ForEach(listed) { BetRow(life: life, store: store, setback: $0) }
            if hidden > 0 || showsAll.wrappedValue {
                Button {
                    kept = BetsTable.ticked(life)
                    showsAll.wrappedValue.toggle()
                } label: {
                    Label(hidden > 0 ? "Show \(hidden) more" : "Show fewer", systemImage: hidden > 0 ? "chevron.down" : "chevron.up")
                }
                .buttonStyle(.link)
                .padding(.horizontal, 8)
                .padding(.top, 6)
                .help(hidden > 0 ? "The ones that move your retirement most are shown first. These move it less" : "Keep only the ones that move your retirement most, and any you ticked")
            }
        }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                Text("What could change your plan").font(.title2).fontWeight(.semibold)
                Text("Tick as many as you like. What can't matter with the rest turns grey and says why. Your plan stays as it is.").foregroundStyle(.secondary)
                Spacer()
                Button("Untick all") {
                    store.setLife("base", "", tickedItems.map { ($0, "") })
                }
                .disabled(tickedItems.isEmpty)
            }
            BetSummary(life: life)
            HStack(alignment: .top, spacing: 32) {
                bets("What could go wrong", wrongRanked, isGood: false, most: BetsTable.mostWrong, showsAll: $showsAllWrong)
                    .frame(maxWidth: .infinity, alignment: .topLeading)
                VStack(alignment: .leading, spacing: 20) {
                    bets("What could go right", rightRanked, isGood: true, most: BetsTable.mostRight, showsAll: $showsAllRight)
                    FixList(life: life, store: store)
                }
                .frame(maxWidth: .infinity, alignment: .topLeading)
            }
        }
        .monospacedDigit()
        .environment(\.highlightsTyped, true)
    }
}
