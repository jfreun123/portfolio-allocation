import SwiftUI

struct DecisionControls: View {
    private enum Naming { case expense, decision }

    let edit: DecisionEdit
    @Binding var opened: String
    @State private var newName = ""
    @State private var isDeleting = false
    @State private var isNaming: Naming?

    private var decision: Decision { edit.decision }

    private var addChange: some View {
        let used = Set(decision.effects.map { LifeItem.target($0.item) })
        return Menu {
            ForEach(["pay", "retirement", "growth"].filter { !used.contains($0) }, id: \.self) { name in
                Button(name == "pay" ? "Pay" : LifeItem.title(name)) { edit.set("set:\(name)", "") }
            }
            Divider()
            Button("Something new each month…") {
                newName = ""
                isNaming = .expense
            }
            if decision.value("add:pay") == nil {
                Button("Extra income each month") { edit.set("add:pay", "") }
            }
            if !used.contains("spending") {
                Button("Spending less overall") { edit.set("spending", "") }
            }
            if used.contains("asset_price"), !used.contains("asset_help") {
                Button("Help from family") { edit.set("asset_help", "") }
            }
            if used.contains("asset_price"), !used.contains("asset_sold") {
                Button("Selling the home later") { edit.set("asset_sold", "") }
            }
            if !used.contains("leave"), decision.effect("set:pay") != nil {
                Button("Money to leave behind") { edit.set("leave", "") }
            }
            if decision.kind == DecisionKind.kids, LifeItem.kids.contains(where: { !used.contains($0) }) {
                Button("Daycare, school and college") {
                    for item in LifeItem.kids where !used.contains(item) { edit.set(item, "") }
                }
            }
            if !used.contains("health_until_65") {
                Button("Health insurance until 65") { edit.set("health_until_65", "") }
            }
            if !used.contains("market_drop") {
                Button("A fall in the market") { edit.set("market_drop", "") }
            }
            if !used.contains("one_off") {
                Button("Receive money once") { edit.set("one_off", "100000") }
                Button("Pay for something once") { edit.set("one_off", "-25000") }
            }
            if !used.contains("asset_price") {
                Button("Buying a home") {
                    for item in ["asset_price", "asset_growth", "asset_down", "asset_rate"] {
                        edit.set(item, "")
                    }
                }
            }
        } label: {
            Label("Add a change", systemImage: "plus")
        }
        .fixedSize()
        .help("Choose something else this decision changes")
    }

    var body: some View {
        HStack(spacing: 14) {
            addChange
            Menu {
                Button("Rename…") {
                    newName = decision.name
                    isNaming = .decision
                }
                Button("Delete", role: .destructive) { isDeleting = true }
            } label: {
                Image(systemName: "ellipsis")
            }
            .menuIndicator(.hidden)
            .fixedSize()
            .help("Rename or delete this decision")
        }
        .monospacedDigit()
        .confirmationDialog("Delete “\(decision.name)”?", isPresented: $isDeleting) {
            Button("Delete", role: .destructive) {
                edit.store.deleteDecision(decision.name)
                opened = ""
            }
        }
        .alert(
            isNaming == .decision ? "Rename this decision" : "What is the new monthly cost?",
            isPresented: Binding(get: { isNaming != nil }, set: { if !$0 { isNaming = nil } }), presenting: isNaming
        ) { naming in
            TextField("Name", text: $newName)
            Button("Cancel", role: .cancel) { newName = "" }
            Button(naming == .decision ? "Rename" : "Add") {
                let name = newName.trimmingCharacters(in: .whitespaces)
                newName = ""
                guard !name.isEmpty else { return }
                if naming == .expense {
                    edit.set("add:expense:\(name)", "")
                } else if name != decision.name, edit.store.renameDecision(decision.name, to: name) {
                    opened = name
                }
            }
        }
    }
}
