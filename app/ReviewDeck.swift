import AppKit
import SwiftUI

final class SwipeTracker: ObservableObject {
    static let threshold: CGFloat = 130

    @Published var offset: CGFloat = 0
    @Published private(set) var commits = 0
    private(set) var lastWasConfirm = true

    private var monitor: Any?
    private var travelX: CGFloat = 0
    private var travelY: CGFloat = 0

    func start() {
        guard monitor == nil else { return }
        monitor = NSEvent.addLocalMonitorForEvents(matching: .scrollWheel) { [weak self] event in
            self?.handle(event)
            return event
        }
    }

    func stop() {
        if let monitor {
            NSEvent.removeMonitor(monitor)
        }
        monitor = nil
    }

    func release() {
        if abs(offset) > SwipeTracker.threshold {
            lastWasConfirm = offset > 0
            commits += 1
        } else {
            withAnimation(.spring(duration: 0.25)) {
                offset = 0
            }
        }
    }

    private func handle(_ event: NSEvent) {
        guard event.momentumPhase.isEmpty else { return }
        if event.phase.contains(.began) {
            travelX = 0
            travelY = 0
        }
        if event.phase.contains(.changed) {
            travelX += event.scrollingDeltaX
            travelY += event.scrollingDeltaY
            offset = abs(travelX) > abs(travelY) ? travelX : 0
        }
        if event.phase.contains(.ended) || event.phase.contains(.cancelled) {
            release()
        }
    }
}

struct ReviewCard: View {
    let item: ReviewItem
    let fromDate: String
    let toDate: String
    @Binding var event: String
    @Binding var note: String

    private var percent: String {
        guard item.oldValue != 0 else { return "" }
        return String(format: "%+.1f%%", Double(item.impact) / Double(item.oldValue) * 100)
    }

    private var hasShares: Bool {
        !item.oldShares.isEmpty || !item.newShares.isEmpty
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            HStack(alignment: .firstTextBaseline) {
                Text(item.parts.count > 1 ? "\(item.symbol) · all \(item.account)" : "\(item.symbol) · \(item.account)")
                    .font(.title3)
                    .fontWeight(.semibold)
                Spacer()
                Text(EventName.title(event)).font(.title3).foregroundStyle(.secondary)
            }

            VStack(alignment: .leading, spacing: 2) {
                HStack(alignment: .firstTextBaseline, spacing: 12) {
                    Image(systemName: Palette.arrow(item.impact))
                        .font(.system(size: 40, weight: .bold))
                    Text(Format.signed(item.impact))
                        .font(.system(size: 72, weight: .bold))
                        .monospacedDigit()
                        .lineLimit(1)
                        .fixedSize()
                }
                .foregroundStyle(Palette.tone(item.impact))
                HStack(spacing: 10) {
                    Text(Format.money(item.oldValue))
                    Image(systemName: "arrow.right").foregroundStyle(.secondary)
                    Text(Format.money(item.newValue))
                    if !percent.isEmpty {
                        Text(percent).foregroundStyle(Palette.tone(item.impact))
                    }
                }
                .font(.title2)
                .monospacedDigit()
            }

            Divider()
            Grid(alignment: .leading, horizontalSpacing: 12, verticalSpacing: 3) {
                if !item.category.isEmpty {
                    GridRow {
                        Text("Label").foregroundStyle(.secondary)
                        Text(item.category).fontWeight(.medium)
                    }
                }
                if !item.name.isEmpty {
                    GridRow {
                        Text("Name").foregroundStyle(.secondary)
                        Text(item.name).lineLimit(1)
                    }
                }
                GridRow {
                    Text("Then").foregroundStyle(.secondary)
                    Text("snapshot from \(Format.snapshotLabel(fromDate))")
                }
                GridRow {
                    Text("Now").foregroundStyle(.secondary)
                    Text("snapshot from \(Format.snapshotLabel(toDate))")
                }
                if let apart = Format.daysBetween(fromDate, toDate) {
                    GridRow {
                        Text("Apart").foregroundStyle(.secondary)
                        Text("\(apart) day\(apart == 1 ? "" : "s")")
                    }
                }
            }
            .font(.callout)
            if hasShares {
                Grid(alignment: .trailing, horizontalSpacing: 24, verticalSpacing: 5) {
                    GridRow {
                        Text("").gridColumnAlignment(.leading)
                        Text("Then")
                        Text("Now")
                        Text("Change")
                        Text("Worth").gridColumnAlignment(.trailing)
                    }
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    GridRow {
                        Text("Price").foregroundStyle(.secondary)
                        Text(item.oldPrice.isEmpty ? "none" : item.oldPrice)
                        Text(item.newPrice.isEmpty ? "none" : item.newPrice)
                        Text(item.priceChange).foregroundStyle(Palette.tone(item.fromPrice))
                        Text(item.fromPrice == 0 ? "" : Format.signed(item.fromPrice))
                            .foregroundStyle(Palette.tone(item.fromPrice))
                    }
                    GridRow {
                        Text("Shares").foregroundStyle(.secondary)
                        Text(item.oldShares.isEmpty ? "none" : item.oldShares)
                        Text(item.newShares.isEmpty ? "none" : item.newShares)
                        Text(item.sharesChange)
                        Text(item.fromShares == 0 ? "" : Format.signed(item.fromShares))
                            .foregroundStyle(Palette.tone(item.fromShares))
                    }
                }
                .font(.callout)
                .monospacedDigit()
            }
            if item.parts.count > 1 {
                VStack(alignment: .leading, spacing: 4) {
                    Text("By account").font(.caption).foregroundStyle(.secondary)
                    Grid(alignment: .trailing, horizontalSpacing: 20, verticalSpacing: 3) {
                        ForEach(item.parts) { part in
                            GridRow {
                                Text(part.account).gridColumnAlignment(.leading).foregroundStyle(.secondary)
                                Text(part.sharesChange.isEmpty || part.sharesChange == "no change"
                                    ? "" : "\(part.sharesChange) shares")
                                Text(Format.money(part.oldValue))
                                Text(Format.money(part.newValue))
                                Text(Format.signed(part.impact)).foregroundStyle(Palette.tone(part.impact))
                            }
                        }
                    }
                    .font(.callout)
                    .monospacedDigit()
                }
            }

            Divider()
            VStack(alignment: .leading, spacing: 8) {
                Text("Not right? Pick what it was.").font(.caption).foregroundStyle(.secondary)
                HStack(spacing: 6) {
                    ForEach(EventName.all, id: \.self) { candidate in
                        if candidate == event {
                            Button(EventName.title(candidate)) { event = candidate }
                                .buttonStyle(.borderedProminent)
                        } else {
                            Button(EventName.title(candidate)) { event = candidate }
                                .buttonStyle(.bordered)
                        }
                    }
                }
                .controlSize(.small)
            }
            TextField("Note (optional)", text: $note)
                .textFieldStyle(.roundedBorder)
        }
        .padding(28)
        .frame(width: 660)
        .background(
            RoundedRectangle(cornerRadius: 16)
                .fill(Color(nsColor: .controlBackgroundColor))
                .shadow(color: .black.opacity(0.18), radius: 12, y: 4)
        )
    }
}

struct AllocationShiftTable: View {
    let diff: Diff

    private func share(_ value: Int, of total: Int) -> Double {
        total == 0 ? 0 : Double(value) / Double(total) * 100
    }

    private var rows: [(shift: AllocationShift, then: Double, now: Double)] {
        diff.allocation
            .filter { $0.oldValue != 0 || $0.newValue != 0 }
            .map { ($0, share($0.oldValue, of: diff.oldTotal), share($0.newValue, of: diff.newTotal)) }
            .sorted { $0.now > $1.now }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            VStack(alignment: .leading, spacing: 4) {
                Text("How your allocation shifted").font(.title2).fontWeight(.semibold)
                Text(
                    "Share of the whole portfolio by label, \(Format.snapshotLabel(diff.from)) to "
                        + "\(Format.snapshotLabel(diff.to))."
                )
                .foregroundStyle(.secondary)
            }
            Grid(alignment: .trailing, horizontalSpacing: 28, verticalSpacing: 9) {
                GridRow {
                    Text("Label").gridColumnAlignment(.leading)
                    Text("Then")
                    Text("Now")
                    Text("Change")
                    Text("Value now")
                }
                .font(.caption)
                .foregroundStyle(.secondary)
                ForEach(rows, id: \.shift.id) { row in
                    let moved = row.now - row.then
                    let cents = Int((moved * 100).rounded())
                    GridRow {
                        Text(row.shift.label)
                        Text(String(format: "%.1f%%", row.then)).foregroundStyle(.secondary)
                        Text(String(format: "%.1f%%", row.now)).fontWeight(.semibold)
                        Label(String(format: "%+.2f pts", moved), systemImage: Palette.arrow(cents))
                            .foregroundStyle(Palette.tone(cents))
                        Text(Format.money(row.shift.newValue)).foregroundStyle(.secondary)
                    }
                }
            }
            .font(.title3)
            .monospacedDigit()
        }
        .padding(28)
        .frame(width: 760, alignment: .leading)
        .background(
            RoundedRectangle(cornerRadius: 16)
                .fill(Color(nsColor: .controlBackgroundColor))
                .shadow(color: .black.opacity(0.18), radius: 12, y: 4)
        )
    }
}

struct ReviewDeck: View {
    let items: [ReviewItem]
    let total: Int
    let diff: Diff
    let fromDate: String
    let toDate: String
    var scrolls = true
    @EnvironmentObject private var store: Store
    @StateObject private var swipe = SwipeTracker()
    @State private var index = 0
    @State private var chosenEvents: [String: String] = [:]
    @State private var notes: [String: String] = [:]
    @State private var isLeaving = false
    @FocusState private var isFocused: Bool

    private var current: ReviewItem? {
        items.isEmpty ? nil : items[min(index, items.count - 1)]
    }

    private func finish(confirm: Bool) {
        guard let item = current, !isLeaving else { return }
        isLeaving = true
        withAnimation(.easeIn(duration: 0.15)) {
            swipe.offset = confirm ? 800 : -800
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.17) {
            if confirm {
                store.review(
                    item, event: chosenEvents[item.id] ?? item.event, note: notes[item.id] ?? item.note)
            } else if !items.isEmpty {
                index = (min(index, items.count - 1) + 1) % items.count
            }
            swipe.offset = 0
            isLeaving = false
        }
    }

    var body: some View {
        VStack(spacing: 18) {
            VStack(spacing: 6) {
                ProgressView(value: Double(total - items.count), total: Double(max(total, 1)))
                    .frame(width: 660)
                Text("\(total - items.count) of \(total) reviewed. Smallest first, so the biggest changes come last.")
                    .foregroundStyle(.secondary)
            }
            if let item = current {
                MaybeScroll(enabled: scrolls) {
                ReviewCard(
                    item: item,
                    fromDate: fromDate,
                    toDate: toDate,
                    event: Binding(
                        get: { chosenEvents[item.id] ?? item.event },
                        set: { chosenEvents[item.id] = $0 }),
                    note: Binding(
                        get: { notes[item.id] ?? item.note },
                        set: { notes[item.id] = $0 })
                )
                .overlay(alignment: .top) {
                    if swipe.offset > 40 {
                        Label("Confirm", systemImage: "checkmark.circle.fill")
                            .font(.headline)
                            .foregroundStyle(Palette.good)
                            .padding(.top, 6)
                    } else if swipe.offset < -40 {
                        Label("Later", systemImage: "clock.arrow.circlepath")
                            .font(.headline)
                            .foregroundStyle(.secondary)
                            .padding(.top, 6)
                    }
                }
                .offset(x: swipe.offset)
                .rotationEffect(.degrees(Double(swipe.offset) / 45))
                .gesture(
                    DragGesture()
                        .onChanged { swipe.offset = $0.translation.width }
                        .onEnded { _ in swipe.release() }
                )
                .id(item.id)
                .padding(.horizontal, 24)
                .padding(.top, 4)
                .padding(.bottom, 20)
                .frame(maxWidth: .infinity)
                }
                .scrollClipDisabled()
                .frame(maxHeight: .infinity, alignment: .top)

                HStack(spacing: 12) {
                    Button {
                        finish(confirm: false)
                    } label: {
                        Label("Later", systemImage: "arrow.left")
                    }
                    Button {
                        finish(confirm: true)
                    } label: {
                        Label("Confirm", systemImage: "arrow.right")
                    }
                    .keyboardShortcut(.defaultAction)
                }
                .controlSize(.large)
                Text("Swipe or drag right to confirm, left to come back to it later. Arrow keys and Return work too.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            } else {
                MaybeScroll(enabled: scrolls) {
                    VStack(spacing: 20) {
                        Label("Every change has been reviewed", systemImage: "checkmark.circle.fill")
                            .font(.title3)
                            .foregroundStyle(Palette.good)
                        AllocationShiftTable(diff: diff)
                    }
                    .padding(.horizontal, 24)
                    .padding(.vertical, 12)
                    .frame(maxWidth: .infinity)
                }
                .frame(maxHeight: .infinity, alignment: .top)
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .focusable()
        .focusEffectDisabled()
        .focused($isFocused)
        .onKeyPress(.rightArrow) {
            finish(confirm: true)
            return .handled
        }
        .onKeyPress(.leftArrow) {
            finish(confirm: false)
            return .handled
        }
        .onChange(of: swipe.commits) {
            finish(confirm: swipe.lastWasConfirm)
        }
        .onAppear {
            swipe.start()
            isFocused = true
        }
        .onDisappear {
            swipe.stop()
        }
    }
}
