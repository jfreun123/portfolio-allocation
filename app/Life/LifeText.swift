import Foundation

enum LifeUnit { case age, dollars, percent }

enum LifeText {
    static func short(_ cents: Int) -> String {
        let dollars = Double(abs(cents)) / 100
        let sign = cents < 0 ? "-" : ""
        if dollars >= 999_950 { return String(format: "%@$%.1fM", sign, dollars / 1_000_000) }
        if dollars >= 1_000 { return String(format: "%@$%.0fK", sign, dollars / 1_000) }
        return String(format: "%@$%.0f", sign, dollars)
    }

    static func written(_ value: Int?, _ unit: LifeUnit) -> String {
        guard let value else { return "" }
        switch unit {
        case .age: return String(value)
        case .dollars: return value % 100 == 0 ? Format.dollars(value) : Format.money(value)
        case .percent: return String(format: "%.2f%%", Double(value) / 100)
        }
    }

    static func percent(_ value: Int) -> String { String(format: "%g%%", Double(value) / 100) }

    static func perMonth(_ yearly: Int) -> String { Format.dollars(Int((Double(yearly) / 12).rounded())) }

    static func perYear(_ cents: Int) -> String { Format.dollars(cents / 100 * 100) }

    static func roundedYear(_ cents: Int) -> String { Format.dollars(Int((Double(cents) / 100).rounded()) * 100) }

    static func yearly(fromMonthly entered: String) -> String {
        let digits = entered.filter { !"$, ".contains($0) }
        return Double(digits).map { String(format: "%.2f", $0 * 12) } ?? entered
    }
}
