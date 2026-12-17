import SwiftUI

enum Format {
    private static let currency: NumberFormatter = {
        let formatter = NumberFormatter()
        formatter.numberStyle = .currency
        formatter.currencyCode = "USD"
        formatter.locale = Locale(identifier: "en_US")
        return formatter
    }()

    static func money(_ cents: Int) -> String {
        let dollars = NSDecimalNumber(value: cents).dividing(by: 100)
        return currency.string(from: dollars) ?? ""
    }

    static func signed(_ cents: Int) -> String {
        cents > 0 ? "+" + money(cents) : money(cents)
    }

    static func percent(_ part: Int, of whole: Int) -> String {
        guard whole != 0 else { return "0.0%" }
        return String(format: "%.1f%%", Double(part) / Double(whole) * 100)
    }

    static func taxType(_ raw: String) -> String {
        switch raw {
        case "taxable": return "Taxable"
        case "roth": return "Roth"
        case "traditional": return "Pre-tax"
        default: return "Unknown"
        }
    }
}

enum EventName {
    static let all = ["bought", "sold", "reinvested dividend", "price change", "cash", "other"]

    static func title(_ event: String) -> String {
        switch event {
        case "bought": return "Bought"
        case "sold": return "Sold"
        case "reinvested dividend": return "Reinvested dividend"
        case "price change": return "Price change"
        case "cash": return "Cash moved"
        default: return "Other"
        }
    }

    static func wantsNote(_ event: String) -> Bool {
        event == "cash" || event == "other"
    }
}

enum Palette {
    static func series(_ scheme: ColorScheme) -> Color {
        scheme == .dark ? Color(red: 0x33 / 255, green: 0x8c / 255, blue: 0xed / 255)
            : Color(red: 0x25 / 255, green: 0x7d / 255, blue: 0xe0 / 255)
    }

    static let good = Color(red: 0x0a / 255, green: 0xac / 255, blue: 0x23 / 255)
    static let critical = Color(red: 0xdc / 255, green: 0x3c / 255, blue: 0x3d / 255)
}

struct ReconcileBadge: View {
    let overview: Overview

    var body: some View {
        if let reconcile = overview.reconcile, let diff = overview.diff {
            if reconcile.reconciled {
                Label("Reconciled against \(diff.from)", systemImage: "checkmark.circle.fill")
                    .foregroundStyle(Palette.good)
            } else {
                Label(
                    "\(reconcile.openItems) of \(reconcile.totalItems) changes since \(diff.from) to review",
                    systemImage: "exclamationmark.triangle.fill"
                )
                .foregroundStyle(Palette.critical)
            }
        } else {
            Label("First snapshot", systemImage: "flag.circle.fill")
                .foregroundStyle(.secondary)
        }
    }
}
