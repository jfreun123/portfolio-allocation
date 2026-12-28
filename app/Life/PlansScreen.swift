import SwiftUI

extension PlanSummary {
    var isNow: Bool { name.isEmpty }
    var title: String { isNow ? "Your plan now" : name }
}

struct PlansScreen: View {
    let life: Life
    let plans: [PlanSummary]?
    var scrolls = true
    @EnvironmentObject private var store: Store
    @State private var isNaming = false
    @State private var newName = ""
    @State private var deleting: PlanSummary?

    private static let width: CGFloat = 190

    private var saved: [PlanSummary] { (plans ?? []).filter { !$0.isNow } }

    private func save() {
        let name = newName.trimmingCharacters(in: .whitespaces)
        if !name.isEmpty { store.savePlan(name) }
    }

    private func line(_ title: String, _ help: String, value: @escaping (PlanSummary) -> String, isBad: @escaping (PlanSummary) -> Bool = { _ in false }) -> some View {
        GridRow {
            Text(title).foregroundStyle(.secondary).help(help)
            ForEach(plans ?? []) { plan in
                Text(plan.problem.isEmpty ? value(plan) : "–")
                    .fontWeight(.medium)
                    .foregroundStyle(plan.problem.isEmpty && isBad(plan) ? Palette.critical : .primary)
                    .frame(minWidth: PlansScreen.width, maxWidth: .infinity, alignment: .leading)
            }
        }
        .frame(height: 34)
    }

    private func age(_ age: Int?, _ plan: PlanSummary) -> String {
        plan.stops == nil ? "not in this plan" : age.map { $0 >= plan.lastAge ? "never retire" : String($0) } ?? "never retire"
    }

    private func end(_ plan: PlanSummary) -> String {
        if let age = plan.outcome.runsOut { return "runs out at \(age)" }
        return LifeText.short(plan.atEnd) + (plan.homeAtEnd > 0 ? " + home" : "")
    }

    private func name(_ plan: PlanSummary) -> some View {
        HStack(spacing: 6) {
            Text(plan.title).fontWeight(.semibold).lineLimit(1).help(plan.title)
            if !plan.isNow {
                Menu {
                    Button("Switch to this plan") { store.usePlan(plan.name) }
                    Button("Replace it with your plan now") { store.savePlan(plan.name) }
                    Divider()
                    Button("Delete…", role: .destructive) { deleting = plan }
                } label: {
                    Image(systemName: "ellipsis")
                }
                .menuStyle(.borderlessButton)
                .menuIndicator(.hidden)
                .fixedSize()
                .help("Switch to this plan, replace it or delete it")
            }
        }
        .frame(minWidth: PlansScreen.width, maxWidth: .infinity, alignment: .leading)
    }

    private var table: some View {
        Grid(alignment: .leading, horizontalSpacing: 24, verticalSpacing: 0) {
            GridRow {
                Text("")
                ForEach(plans ?? []) { name($0) }
            }
            .padding(.bottom, 8)
            Divider()
            line("You could retire at", "The first age your money lasts and leaves what you want", value: { age($0.outcome.earliest, $0) }, isBad: { $0.stops != nil && $0.outcome.earliest == nil })
            Divider()
            line("In 9 of 10 real markets", "The first age your money lasts in 9 of 10 real markets since 1928. It doesn't count what you want to leave behind", value: { age($0.safeAge, $0) }, isBad: { $0.stops != nil && $0.safeAge == nil })
            Divider()
            line("You plan to retire at", "The age set in that plan", value: { $0.stops.map(String.init) ?? "not in this plan" })
            Divider()
            line("Saved at 60", "In today's money, home aside", value: { $0.atSixty.map(LifeText.short) ?? "–" }, isBad: { ($0.atSixty ?? 0) < 0 })
            Divider()
            line("Spending once retired", "Everything you'd spend in a month in the first year you stop work, in today's money", value: { $0.spentAfter.map { LifeText.perMonth($0) + " a month" } ?? "–" })
            Divider()
            line("At the end", "What's left at the last age in the plan, in today's money", value: end, isBad: { $0.outcome.runsOut != nil })
            Divider()
            line("Things ticked", "From “What could change it”. They're counted here", value: { $0.ticked == 0 ? "none" : String($0.ticked) })
        }
        .font(.title3)
    }

    private var saveButton: some View {
        Button("Save your plan as…") {
            newName = ""
            isNaming = true
        }
        .help("Keeps a copy of your plan as it is now, with everything you ticked")
    }

    private var nothingSaved: some View {
        VStack(spacing: 12) {
            Image(systemName: "square.split.2x1").font(.system(size: 34)).foregroundStyle(.tertiary)
            Text("Your saved plans go here").font(.title3).fontWeight(.semibold)
            Text("Save this one, turn the condo off under “What I want”, and come back to see the two side by side.")
                .foregroundStyle(.secondary).multilineTextAlignment(.center).frame(maxWidth: 380)
            saveButton
        }
        .frame(maxWidth: .infinity, minHeight: 280)
        .background(RoundedRectangle(cornerRadius: 10).strokeBorder(Color.secondary.opacity(0.35), style: StrokeStyle(lineWidth: 1, dash: [6, 5])))
    }

    private func differences(_ plan: PlanSummary) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(plan.name).font(.headline)
            if !plan.problem.isEmpty { WarningLine(text: "This plan can't be read: \(plan.problem)") }
            if plan.problem.isEmpty, plan.changes.isEmpty { Text("The same as your plan now.").foregroundStyle(.secondary) }
            Grid(alignment: .leading, horizontalSpacing: 20, verticalSpacing: 4) {
                ForEach(plan.changes) { change in
                    GridRow {
                        Text(change.title(in: life))
                        Text(change.text(change.now)).foregroundStyle(.secondary)
                        Image(systemName: "arrow.right").font(.caption).foregroundStyle(.tertiary)
                        Text(change.text(change.there)).fontWeight(.medium)
                    }
                }
            }
        }
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 22) {
                HStack(alignment: .firstTextBaseline, spacing: 12) {
                    Text("Compare plans").font(.system(size: 28, weight: .semibold))
                    Text("Save your plan, change it, then see the two side by side. All in today's money.").foregroundStyle(.secondary)
                    Spacer()
                    if !saved.isEmpty { saveButton }
                }
                if plans == nil {
                    Text("Working it out…").font(.title3)
                } else {
                    if saved.isEmpty {
                        SideBySide {
                            table
                        } trailing: {
                            nothingSaved
                        }
                    } else {
                        table
                        Text("What's different from your plan now").font(.title2).fontWeight(.semibold)
                        TwoColumns(items: saved, minWidth: 480, rowSpacing: 22, row: differences)
                    }
                }
            }
            .monospacedDigit()
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(24)
        }
        .alert("What should this plan be called?", isPresented: $isNaming) {
            TextField("Rent forever", text: $newName)
            Button("Cancel", role: .cancel) {}
            Button("Save", action: save)
        } message: {
            Text("A saved plan with the same name is replaced.")
        }
        .confirmationDialog("Delete “\(deleting?.name ?? "")”?", isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } }), presenting: deleting) { plan in
            Button("Delete", role: .destructive) { store.deletePlan(plan.name) }
        }
    }
}
