import SwiftUI

struct StageTable: View {
    let stages: [Stage]
    let events: [Int: String]
    let hasPartner: Bool
    let open: (String) -> Void
    @State private var shown: Int?

    private static let names = [
        "mortgage": "Mortgage", "health_until_65": "Health insurance until 65", "partner_costs": "Partner's spending",
        "kids_daycare": "Daycare", "kids_tuition": "School", "kids_school": "After-school and camps", "kids_college": "College",
    ]

    static func name(_ item: String) -> String {
        names[item] ?? (item.hasPrefix("expense:") ? String(item.dropFirst(8)) : item)
    }

    private func monthly(_ yearly: Int) -> String { Format.dollars(Int((Double(yearly) / 12).rounded())) }

    private func signed(_ yearly: Int) -> String { (yearly > 0 ? "+" : "") + monthly(yearly) }

    private func amount(_ yearly: Int) -> some View {
        Text(yearly == 0 ? "–" : monthly(yearly))
            .foregroundStyle(yearly < 0 ? Palette.critical : yearly == 0 ? .secondary : .primary)
            .frame(width: 92, alignment: .trailing)
    }

    private func heading(_ title: String, _ help: String, width: CGFloat = 92) -> some View {
        Text(title).frame(width: width, alignment: .trailing).help(help)
    }

    private func year(_ cents: Int, width: CGFloat = 92) -> some View {
        Text(cents == 0 ? "–" : Format.dollars(cents / 100 * 100))
            .foregroundStyle(cents < 0 ? Palette.critical : cents == 0 ? .secondary : .primary)
            .frame(width: width, alignment: .trailing)
    }

    private func total(_ title: String, _ yearly: Int, isBold: Bool = false) -> some View {
        GridRow {
            Text(title)
            Text(monthly(yearly))
            Text(Format.dollars(yearly / 100 * 100))
        }
        .fontWeight(isBold ? .semibold : .regular)
        .foregroundStyle(yearly < 0 ? Palette.critical : isBold ? Palette.good : .primary)
    }

    private func before(_ index: Int) -> [String: Int] {
        guard index > 0 else { return [:] }
        return Dictionary(stages[index - 1].budget.map { ($0.item, $0.amount) }, uniquingKeysWith: +)
    }

    private func reason(_ index: Int) -> String {
        let stage = stages[index]
        if let event = events[stage.firstAge] { return event }
        guard index > 0 else { return "Today" }
        let old = before(index)
        let now = Dictionary(stage.budget.map { ($0.item, $0.amount) }, uniquingKeysWith: +)
        let moved = Set(old.keys).union(now.keys).map { ($0, (now[$0] ?? 0) - (old[$0] ?? 0)) }.max { abs($0.1) < abs($1.1) }
        guard let moved, moved.1 != 0 else { return "Pay changes" }
        return "\(StageTable.name(moved.0)) \(moved.1 > 0 ? "goes up" : "goes down")"
    }

    private func row(_ index: Int) -> some View {
        let stage = stages[index]
        let isOpen = shown == stage.firstAge
        return Button { shown = isOpen ? nil : stage.firstAge } label: {
            HStack(spacing: 12) {
                Image(systemName: isOpen ? "chevron.down" : "chevron.right").foregroundStyle(.secondary).frame(width: 12)
                Text(stage.firstAge == stage.lastAge ? "\(stage.firstAge)" : "\(stage.firstAge) to \(stage.lastAge)").frame(width: 70, alignment: .leading)
                year(stage.ownPay)
                if hasPartner { year(stage.partnerPay) }
                year(stage.spent)
                year(stage.contributed)
                year(stage.saved, width: 118).fontWeight(.medium)
                Text(reason(index)).foregroundStyle(.secondary).lineLimit(1).padding(.leading, 20)
                Spacer(minLength: 0)
            }
            .frame(height: 28)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .help(isOpen ? "Hide this budget" : "Show every cost in this budget")
    }

    private func breakdown(_ index: Int) -> some View {
        let stage = stages[index]
        let old = before(index)
        let lines = stage.budget.sorted { ($0.amount, $1.item) > ($1.amount, $0.item) }
        let gone = old.filter { item, _ in !lines.contains { $0.item == item } }.map { StageTable.name($0.key) }.sorted()
        return VStack(alignment: .leading, spacing: 8) {
            Grid(alignment: .leading, horizontalSpacing: 20, verticalSpacing: 5) {
                GridRow {
                    Text("Cost")
                    Text("A month").gridColumnAlignment(.trailing)
                    Text("A year").gridColumnAlignment(.trailing)
                    if index > 0 {
                        Text("Change").gridColumnAlignment(.trailing)
                        Text("Set by")
                    }
                }
                .font(.callout)
                .foregroundStyle(.secondary)
                ForEach(lines) { line in
                    let change = line.amount - (old[line.item] ?? 0)
                    GridRow {
                        Text(StageTable.name(line.item))
                        Text(monthly(line.amount))
                        Text(Format.dollars(line.amount / 100 * 100))
                        if index > 0 {
                            Text(abs(change) < 600 ? "" : signed(change)).foregroundStyle(.secondary)
                            source(line.source)
                        }
                    }
                }
                GridRow {
                    Text("Total costs")
                    Text(monthly(stage.spent))
                    Text(Format.dollars(stage.spent / 100 * 100))
                    Text(index == 0 || abs(stage.spent - stages[index - 1].spent) < 600 ? "" : signed(stage.spent - stages[index - 1].spent)).foregroundStyle(.secondary)
                    Text("")
                }
                .fontWeight(.semibold)
                .padding(.top, 4)
                Divider()
                total("Take-home pay", stage.ownPay + stage.partnerPay)
                total("Into investments", stage.left)
                total("Into 401(k) plans", stage.contributed)
                total("Added to savings", stage.saved, isBold: true)
            }
            if !gone.isEmpty { Text("No longer paid: \(gone.joined(separator: ", "))").foregroundStyle(.secondary) }
        }
        .padding(14)
        .frame(maxWidth: index == 0 ? 400 : 640, alignment: .leading)
        .background(RoundedRectangle(cornerRadius: 8).fill(Color.secondary.opacity(0.08)))
        .padding(.leading, 24)
        .padding(.vertical, 6)
    }

    @ViewBuilder private func source(_ text: String) -> some View {
        let first = text.components(separatedBy: " + ").first ?? ""
        Button(text.isEmpty ? "What I do now" : text) { open(first) }
            .buttonStyle(.link)
            .help("Open this to change it")
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                Text("Your budget at each stage").font(.title2).fontWeight(.semibold)
                Text("a year").foregroundStyle(.secondary)
            }
            HStack(spacing: 12) {
                Text("").frame(width: 12)
                Text("Age").frame(width: 70, alignment: .leading)
                heading(hasPartner ? "Your pay" : "Take-home", "After tax and your 401(k)")
                if hasPartner { heading("Partner's pay", "After tax and their 401(k)") }
                heading("Total costs", "Housing and everything else you spend. Click a row to see each cost")
                heading("401(k) plans", "What you and your companies put in")
                heading("Added to savings", "Pay less total costs, plus the 401(k). Below zero, it comes out of your savings", width: 118)
                Text("What changes").padding(.leading, 20)
            }
            .font(.callout)
            .foregroundStyle(.secondary)
            .padding(.top, 12)
            .padding(.bottom, 6)
            Divider()
            ForEach(Array(stages.indices), id: \.self) { index in
                row(index)
                if shown == stages[index].firstAge { breakdown(index) }
            }
        }
        .monospacedDigit()
    }
}
