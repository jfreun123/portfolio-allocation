import Charts
import SwiftUI

struct ChartNote {
    let title: String
    let detail: String?
}

struct ChartHover: View {
    let proxy: ChartProxy
    let ages: ClosedRange<Int>
    let notes: [Int: ChartNote]
    let select: (Int) -> Void
    @State private var age: Int?
    @State private var noteWidth: CGFloat = 0

    var body: some View {
        GeometryReader { space in
            let plot = proxy.plotFrame.map { space[$0] } ?? .zero
            ZStack(alignment: .topLeading) {
                Rectangle()
                    .fill(.clear)
                    .contentShape(Rectangle())
                    .onContinuousHover { phase in
                        var found: Int?
                        if case .active(let point) = phase, plot.contains(point), plot.width > 0 {
                            let part = (point.x - plot.minX) / plot.width
                            found = ages.lowerBound + Int((part * CGFloat(ages.count - 1)).rounded())
                        }
                        if found != age { age = found }
                    }
                    .onTapGesture { if let age { select(age) } }
                if let age, let note = notes[age], let x = proxy.position(forX: age) {
                    let line = plot.minX + x
                    Rectangle()
                        .fill(Color.secondary.opacity(0.5))
                        .frame(width: 1, height: plot.height)
                        .offset(x: line, y: plot.minY)
                        .allowsHitTesting(false)
                    VStack(alignment: .leading, spacing: 2) {
                        Text(note.title).fontWeight(.semibold)
                        if let detail = note.detail { Text(detail).foregroundStyle(.secondary) }
                    }
                    .font(.callout)
                    .monospacedDigit()
                    .fixedSize()
                    .padding(8)
                    .background(RoundedRectangle(cornerRadius: 6).fill(.background).shadow(radius: 2))
                    .background {
                        GeometryReader { box in
                            Color.clear
                                .onAppear { noteWidth = box.size.width }
                                .onChange(of: box.size.width) { noteWidth = box.size.width }
                        }
                    }
                    .offset(x: min(max(line - noteWidth / 2, plot.minX), plot.maxX - noteWidth), y: plot.minY)
                    .allowsHitTesting(false)
                }
            }
        }
    }
}
