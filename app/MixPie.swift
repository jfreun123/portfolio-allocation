import Charts
import SwiftUI

struct MixPie: View {
    struct Part: Identifiable {
        let label: String
        let title: String
        let value: Int
        let color: Color
        var id: String { label }
    }

    let parts: [Part]
    let wholeTotal: Int
    let isPartial: Bool
    @Binding var focus: String?
    @State private var angle: Double?

    private func label(at angle: Double?) -> String? {
        guard let angle else { return nil }
        var running = 0.0
        for part in parts {
            running += Double(part.value)
            if angle <= running {
                return part.label
            }
        }
        return nil
    }

    var body: some View {
        let focused = parts.first { $0.label == focus }
        Chart(parts) { part in
            SectorMark(
                angle: .value("Value", Double(part.value)),
                innerRadius: .ratio(0.6),
                outerRadius: .ratio(focused?.label == part.label ? 1.0 : 0.95),
                angularInset: 1
            )
            .foregroundStyle(part.color)
            .opacity(focused == nil || focused?.label == part.label ? 1 : 0.35)
        }
        .chartLegend(.hidden)
        .chartAngleSelection(value: $angle)
        .chartBackground { _ in
            VStack(spacing: 2) {
                if let focused {
                    Text(focused.title).font(.caption).multilineTextAlignment(.center).lineLimit(3)
                    Text(Format.percent(focused.value, of: wholeTotal)).font(.title2).fontWeight(.semibold)
                    Text(Format.money(focused.value)).font(.caption).foregroundStyle(.secondary)
                } else {
                    Text(Format.dollars(parts.reduce(0) { $0 + $1.value })).font(.headline)
                    Text(isPartial ? "shown lines" : "total").font(.caption).foregroundStyle(.secondary)
                }
            }
            .monospacedDigit()
            .frame(width: 116)
        }
        .frame(width: 240, height: 240)
        .animation(.easeOut(duration: 0.12), value: focus)
        .onChange(of: angle) { focus = label(at: angle) }
    }
}
