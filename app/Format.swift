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

    static func dollars(_ cents: Int) -> String {
        String(money(Int((Double(cents) / 100).rounded()) * 100).dropLast(3))
    }

    static func signedDollars(_ cents: Int) -> String {
        String(signed(Int((Double(cents) / 100).rounded()) * 100).dropLast(3))
    }

    static func percent(_ part: Int, of whole: Int) -> String {
        guard whole != 0 else { return "0.0%" }
        return String(format: "%.1f%%", Double(part) / Double(whole) * 100)
    }

    private static let isoDay: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "yyyy-MM-dd"
        formatter.locale = Locale(identifier: "en_US_POSIX")
        return formatter
    }()

    private static let shortDay: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "MMM d, yyyy"
        formatter.locale = Locale(identifier: "en_US")
        return formatter
    }()

    static func daysBetween(_ earlier: String, _ later: String) -> Int? {
        guard let start = isoDay.date(from: earlier), let end = isoDay.date(from: later) else { return nil }
        return Calendar.current.dateComponents([.day], from: start, to: end).day
    }

    static func daysAgo(_ day: String) -> String {
        guard let date = isoDay.date(from: day),
            let days = Calendar.current.dateComponents(
                [.day], from: date, to: Calendar.current.startOfDay(for: Date())
            ).day
        else { return "" }
        switch days {
        case 0: return "today"
        case 1: return "yesterday"
        case let count where count > 1: return "\(count) days ago"
        default: return ""
        }
    }

    static func snapshotLabel(_ day: String, showsAgo: Bool = true) -> String {
        guard let date = isoDay.date(from: day) else { return day }
        let ago = daysAgo(day)
        return ago.isEmpty || !showsAgo ? shortDay.string(from: date) : "\(shortDay.string(from: date)) (\(ago))"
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

struct AccuracyBadge: View {
    let audit: Audit

    var body: some View {
        if audit.failed > 0 {
            Label(
                "\(audit.failed) accuracy check\(audit.failed == 1 ? "" : "s") failed",
                systemImage: "xmark.octagon.fill"
            )
            .foregroundStyle(Palette.critical)
        } else if audit.warned > 0 {
            Label(
                "\(audit.checks.count - audit.warned) checks passed, \(audit.warned) to look at",
                systemImage: "checkmark.shield.fill"
            )
            .foregroundStyle(.secondary)
        } else {
            Label("All \(audit.checks.count) accuracy checks passed", systemImage: "checkmark.shield.fill")
                .foregroundStyle(Palette.good)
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

    private static let lightSeries: [UInt32] = [
        0x257de0, 0xf47230, 0x00b894, 0xf2a600, 0xee7fac, 0x008a17, 0x6a4ce2, 0xec4647,
    ]
    private static let darkSeries: [UInt32] = [
        0x338ced, 0xe76624, 0x00a888, 0xd28e05, 0xe24d8b, 0x0aac23, 0x9887ef, 0xeb6263,
    ]

    private static func color(_ hex: UInt32) -> Color {
        Color(
            red: Double((hex >> 16) & 0xff) / 255, green: Double((hex >> 8) & 0xff) / 255,
            blue: Double(hex & 0xff) / 255)
    }

    static func categorical(_ index: Int, _ scheme: ColorScheme) -> Color {
        let ramp = scheme == .dark ? darkSeries : lightSeries
        return index < ramp.count ? color(ramp[index]) : Color(white: scheme == .dark ? 0.62 : 0.54)
    }

    static let workBet = color(0xe8641f)
    static let familyBet = color(0x8a5ce6)
    static let healthBet = color(0xd6336c)
    static let moneyBet = color(0x009d8a)
    static let warning = Color(red: 0xfb / 255, green: 0xb3 / 255, blue: 0x15 / 255)

    static func tone(_ cents: Int) -> Color {
        cents > 0 ? good : (cents < 0 ? critical : Color.secondary)
    }

    static func arrow(_ cents: Int) -> String {
        cents > 0 ? "arrow.up.right" : (cents < 0 ? "arrow.down.right" : "equal")
    }

    static let good = Color(red: 0x0a / 255, green: 0xac / 255, blue: 0x23 / 255)
    static let critical = Color(red: 0xdc / 255, green: 0x3c / 255, blue: 0x3d / 255)
}

struct ReconcileBadge: View {
    let overview: Overview

    var body: some View {
        if let reconcile = overview.reconcile, let diff = overview.diff {
            if !reconcile.reviewable {
                Label("Comparing with \(diff.from)", systemImage: "arrow.left.arrow.right.circle.fill")
                    .foregroundStyle(.secondary)
            } else if reconcile.reconciled {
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
