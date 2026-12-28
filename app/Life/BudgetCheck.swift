import SwiftUI

enum BudgetCheck {
    case none
    case ynab
    case now

    private static let closeShare = 0.1
    private static let closeAmount = 30_000

    var heading: String {
        switch self {
        case .none: return ""
        case .ynab: return "Next to YNAB"
        case .now: return "Than now"
        }
    }

    var help: String {
        switch self {
        case .none: return ""
        case .ynab: return "Your monthly average when you last filled in from YNAB. “About” is within 10%, or $25 a month"
        case .now: return "How much more or less than you spend today, in today's money. Once you're married, it's the two of you next to you alone"
        }
    }

    static func isClose(_ amount: Int, _ base: Int) -> Bool {
        abs(amount - base) <= max(closeAmount, Int(Double(base) * closeShare))
    }

    static func besideYnab(_ amount: Int, _ base: Int) -> String {
        if amount == 0, base == 0 { return "" }
        if base == 0 { return "not in YNAB" }
        if isClose(amount, base) { return "about YNAB" }
        return "\(LifeText.perMonth(abs(amount - base))) \(amount > base ? "more" : "less") than YNAB"
    }

    static func thanNow(_ amount: Int, _ base: Int) -> String {
        if base <= 0 { return amount > 0 ? "new" : "" }
        let percent = Int((Double(amount - base) / Double(base) * 100).rounded())
        return percent == 0 ? "same" : "\(percent > 0 ? "+" : "−")\(abs(percent))%"
    }

    static func each(_ amount: Int, _ base: Int) -> String {
        guard base > 0 else { return "" }
        let share = thanNow(amount / 2, base)
        return share == "same" ? "each spends what you do now" : "\(share) each, for two"
    }
}

struct BudgetCheckCell: View {
    let check: BudgetCheck
    let amount: Int
    let base: Int

    private var text: String { check == .ynab ? BudgetCheck.besideYnab(amount, base) : BudgetCheck.thanNow(amount, base) }

    private var icon: String {
        base == 0 ? "questionmark.circle" : BudgetCheck.isClose(amount, base) ? "checkmark.circle.fill" : amount > base ? "arrow.up.circle.fill" : "arrow.down.circle.fill"
    }

    private var help: String {
        let name = check == .ynab ? "YNAB says" : "You spend"
        return "\(name) \(LifeText.perMonth(base)) a month\(check == .now ? " now" : "")"
    }

    var body: some View {
        if check == .ynab {
            HStack(spacing: 5) {
                if !text.isEmpty { Image(systemName: icon).foregroundStyle(BudgetCheck.isClose(amount, base) && base > 0 ? Palette.good : Color.orange) }
                Text(text).foregroundStyle(.secondary)
            }
            .lineLimit(1)
            .fixedSize()
            .help(help)
        } else {
            Text(text).foregroundStyle(text == "same" || text == "new" ? .secondary : .primary).help(help)
        }
    }
}
