import Foundation

enum MoneyText {
    private static let mostDigits = 12

    static func isKept(_ character: Character) -> Bool {
        ("0"..."9").contains(character) || character == "." || character == "-"
    }

    static func format(_ entered: String) -> String {
        var whole = ""
        var cents: String?
        for character in entered where ("0"..."9").contains(character) || character == "." {
            if character == "." {
                cents = cents ?? ""
            } else if let known = cents {
                cents = known.count < 2 ? known + String(character) : known
            } else if whole.count < mostDigits {
                whole.append(character)
            }
        }
        let sign = entered.first { !$0.isWhitespace && $0 != "$" } == "-" ? "-" : ""
        if whole.isEmpty, cents == nil { return sign }
        whole = String(whole.drop { $0 == "0" })
        if whole.isEmpty { whole = "0" }
        var grouped = ""
        for (index, digit) in whole.enumerated() {
            if index > 0, (whole.count - index) % 3 == 0 { grouped.append(",") }
            grouped.append(digit)
        }
        return sign + "$" + grouped + (cents.map { "." + $0 } ?? "")
    }

    static func expand(_ entered: String) -> String? {
        guard let letter = entered.lowercased().last(where: { !$0.isWhitespace }), let scale = ["k": 1_000.0, "m": 1_000_000.0][letter],
            let amount = Double(entered.filter(isKept))
        else { return nil }
        return format(String(format: "%.0f", amount * scale))
    }

    static func edit(_ entered: String, caret: Int) -> (text: String, caret: Int) {
        if let expanded = expand(entered) { return (expanded, expanded.count) }
        let text = format(entered)
        let after = entered.dropFirst(caret).filter(isKept).count
        var place = text.count
        var passed = 0
        for character in text.reversed() where passed < after {
            place -= 1
            if isKept(character) { passed += 1 }
        }
        return (text, max(place, text.hasPrefix("-$") ? 2 : text.hasPrefix("$") ? 1 : 0))
    }
}
