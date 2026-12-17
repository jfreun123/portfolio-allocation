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
    @Binding var event: String
    @Binding var note: String

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            HStack(alignment: .firstTextBaseline) {
                Text(EventName.title(event)).font(.title2).fontWeight(.semibold)
                Spacer()
                Text(Format.signed(item.impact))
                    .font(.system(size: 30, weight: .semibold))
                    .monospacedDigit()
            }
            VStack(alignment: .leading, spacing: 4) {
                Text("\(item.symbol) · \(item.account)").font(.title3)
                Text(item.summary).foregroundStyle(.secondary)
            }
            Grid(alignment: .trailing, horizontalSpacing: 28, verticalSpacing: 10) {
                GridRow {
                    Text("").gridColumnAlignment(.leading)
                    Text("Then")
                    Text("Now")
                    Text("Change")
                }
                .font(.caption)
                .foregroundStyle(.secondary)
                if !item.oldShares.isEmpty || !item.newShares.isEmpty {
                    GridRow {
                        Text("Shares").foregroundStyle(.secondary)
                        Text(item.oldShares.isEmpty ? "none" : item.oldShares)
                        Text(item.newShares.isEmpty ? "none" : item.newShares)
                        Text(item.sharesChange).fontWeight(.semibold)
                    }
                    GridRow {
                        Text("Price").foregroundStyle(.secondary)
                        Text(item.oldPrice.isEmpty ? "none" : item.oldPrice)
                        Text(item.newPrice.isEmpty ? "none" : item.newPrice)
                        Text(item.priceChange).fontWeight(.semibold)
                    }
                }
                GridRow {
                    Text("Value").foregroundStyle(.secondary)
                    Text(Format.money(item.oldValue))
                    Text(Format.money(item.newValue))
                    Text(Format.signed(item.impact)).fontWeight(.semibold)
                }
            }
            .font(.title3)
            .monospacedDigit()
            if item.fromPrice != 0 && item.fromShares != 0 {
                HStack(spacing: 28) {
                    VStack(alignment: .leading, spacing: 4) {
                        Text("From the price moving").font(.caption).foregroundStyle(.secondary)
                        Text(Format.signed(item.fromPrice)).font(.title3).monospacedDigit()
                    }
                    VStack(alignment: .leading, spacing: 4) {
                        Text("From the share count changing").font(.caption).foregroundStyle(.secondary)
                        Text(Format.signed(item.fromShares)).font(.title3).monospacedDigit()
                    }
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

struct ReviewDeck: View {
    let items: [ReviewItem]
    let total: Int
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
                ReviewCard(
                    item: item,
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
                Label("Every change has been reviewed", systemImage: "checkmark.circle.fill")
                    .font(.title3)
                    .foregroundStyle(Palette.good)
                    .padding(40)
            }
        }
        .frame(maxWidth: .infinity)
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
