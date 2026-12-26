import Foundation

enum Prices {
    private static let isoDay: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "yyyy-MM-dd"
        formatter.locale = Locale(identifier: "en_US_POSIX")
        formatter.timeZone = TimeZone(identifier: "America/New_York")
        return formatter
    }()

    static let benchmarks: [(symbol: String, name: String)] = [
        ("VOO", "S&P 500"), ("VT", "World stocks"), ("AOR", "60% stocks, 40% bonds"),
    ]

    static let riskFree = (symbol: "BIL", name: "Treasury bills")

    static func benchmarksCSV(from start: String) async -> (csv: String, missing: [String]) {
        var lines = ["symbol,name,date,price"]
        var missing: [String] = []
        for fund in benchmarks + [riskFree] {
            let points = await history(for: fund.symbol, from: start, adjusted: true)
            if points.isEmpty {
                missing.append(fund.symbol)
                continue
            }
            for point in points {
                lines.append("\(fund.symbol),\"\(fund.name)\",\(point.day),\(String(format: "%.4f", point.close))")
            }
        }
        return (lines.joined(separator: "\n") + "\n", missing)
    }

    static func keeping(_ missing: [String], of file: URL, in csv: String) -> String {
        guard !missing.isEmpty, let earlier = try? String(contentsOf: file, encoding: .utf8) else { return csv }
        let kept = earlier.split(separator: "\n").dropFirst().filter { line in
            missing.contains(String(line.prefix { $0 != "," }))
        }
        return kept.isEmpty ? csv : csv + kept.joined(separator: "\n") + "\n"
    }

    static func history(for symbol: String, from start: String, adjusted: Bool = false) async -> [(day: String, close: Double)] {
        let ticker = symbol.replacingOccurrences(of: ".", with: "-")
        let twoYears: TimeInterval = 730 * 86_400
        let margin: TimeInterval = 14 * 86_400
        let first = min(
            (isoDay.date(from: start) ?? Date()).addingTimeInterval(-margin), Date().addingTimeInterval(-twoYears))
        let span = "period1=\(Int(first.timeIntervalSince1970))&period2=\(Int(Date().timeIntervalSince1970))"
        guard let escaped = ticker.addingPercentEncoding(withAllowedCharacters: .alphanumerics),
            let url = URL(string: "https://query1.finance.yahoo.com/v8/finance/chart/\(escaped)?\(span)&interval=1d")
        else { return [] }
        var request = URLRequest(url: url)
        request.setValue("Mozilla/5.0", forHTTPHeaderField: "User-Agent")
        request.timeoutInterval = 30
        guard let (data, response) = try? await URLSession.shared.data(for: request),
            (response as? HTTPURLResponse)?.statusCode == 200,
            let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
            let chart = json["chart"] as? [String: Any],
            let result = (chart["result"] as? [[String: Any]])?.first,
            let stamps = result["timestamp"] as? [Double],
            let indicators = result["indicators"] as? [String: Any],
            let quote = (indicators["quote"] as? [[String: Any]])?.first,
            let raw = quote["close"] as? [Any]
        else { return [] }
        var closes = raw
        if adjusted {
            guard let series = (indicators["adjclose"] as? [[String: Any]])?.first,
                let values = series["adjclose"] as? [Any]
            else { return [] }
            closes = values
        }
        var points: [(String, Double)] = []
        for (index, stamp) in stamps.enumerated() where index < closes.count {
            if let close = closes[index] as? Double, close > 0 {
                points.append((isoDay.string(from: Date(timeIntervalSince1970: stamp)), close))
            }
        }
        return points
    }

    static func csv(for symbols: [String], from start: String) async -> (csv: String, missing: [String]) {
        var lines = ["symbol,date,price"]
        var missing: [String] = []
        for symbol in symbols.sorted() {
            let points = await history(for: symbol, from: start)
            if points.isEmpty {
                missing.append(symbol)
                continue
            }
            for point in points {
                lines.append("\(symbol),\(point.day),\(String(format: "%.4f", point.close))")
            }
        }
        return (lines.joined(separator: "\n") + "\n", missing)
    }
}
