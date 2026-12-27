import SwiftUI

struct TotalPayRow: View {
    let entry: LifeValue?
    let detail: String
    let save: (String) -> Void

    var body: some View {
        GridRow {
            InfoLabel(title: "Total pay", detail: detail).gridColumnAlignment(.leading)
            Text("")
            AmountField(entry: entry, unit: .dollars, width: 88, save: save)
                .help("A year, before tax, bonus included. Changing it resets take-home pay and the 401(k) to match")
        }
    }
}
