import SwiftUI

struct CouldChangeScreen: View {
    let life: Life
    var scrolls = true
    @EnvironmentObject private var store: Store

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 20) {
                if life.setbacks.isEmpty {
                    Text("Add your date of birth under “What I want” first.").font(.title3)
                } else {
                    Sealed { BetsTable(life: life, store: store) }
                    LifeResults(life: life, shown: life.asTicked.first ?? life, ticked: life.asTicked.isEmpty ? [] : life.tickedLabels, open: store.show)
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
    }
}
