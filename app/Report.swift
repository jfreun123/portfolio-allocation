import SwiftUI

enum Report {
    static let pageSize = CGSize(width: 612, height: 792)
    static let rowsPerPage = 44

    enum Line: Identifiable {
        case account(Account)
        case holding(Holding, String)
        case change(ReviewItem)

        var id: String {
            switch self {
            case .account(let account): return "account|\(account.name)"
            case .holding(let holding, let account): return "holding|\(account)|\(holding.symbol)"
            case .change(let change): return "change|\(change.id)"
            }
        }
    }

    static func fileName(_ overview: Overview) -> String {
        "Portfolio snapshot \(overview.version) - \(overview.date).pdf"
    }

    static func performance(_ overview: Overview, dataDirectory: String) -> (history: History?, gains: Gains?) {
        guard let gains = try? Engine.gains(dataDirectory: dataDirectory), gains.to == overview.date,
            let history = try? Engine.history(
                dataDirectory: dataDirectory, includeEstimates: true,
                from: gains.periods.first { $0.name == "1 year" }?.from ?? "")
        else { return (nil, nil) }
        return (history, gains)
    }

    static func chunks(_ lines: [Line]) -> [[Line]] {
        var pages: [[Line]] = []
        var index = 0
        while index < lines.count {
            let end = min(index + rowsPerPage, lines.count)
            pages.append(Array(lines[index..<end]))
            index = end
        }
        return pages
    }

    @MainActor
    static func pages(_ overview: Overview, history: History?, gains: Gains?) -> [AnyView] {
        var holdingLines: [Line] = []
        for account in overview.accounts {
            holdingLines.append(.account(account))
            holdingLines.append(contentsOf: account.holdings.map { .holding($0, account.name) })
        }
        let changeLines = (overview.reconcile?.items ?? []).map { Line.change($0) }

        var bodies: [AnyView] = [AnyView(ReportSummary(overview: overview))]
        if let history, let gains, history.exactFlows, !gains.periods.isEmpty {
            bodies.append(AnyView(ReportPerformance(history: history, gains: gains)))
        }
        for chunk in chunks(holdingLines) {
            bodies.append(AnyView(ReportLines(title: "Holdings", overview: overview, lines: chunk)))
        }
        if let diff = overview.diff {
            let title = "What changed since snapshot \(overview.version - 1) (\(diff.from)), smallest first"
            for chunk in chunks(changeLines) {
                bodies.append(AnyView(ReportLines(title: title, overview: overview, lines: chunk)))
            }
        }
        return bodies.enumerated().map { index, content in
            AnyView(ReportPage(overview: overview, number: index + 1, count: bodies.count, content: content))
        }
    }

    @MainActor
    static func write(_ overview: Overview, history: History?, gains: Gains?, to directory: URL) throws -> URL {
        let url = directory.appendingPathComponent(fileName(overview))
        try write(overview, history: history, gains: gains, file: url)
        return url
    }

    @MainActor
    static func write(_ overview: Overview, history: History?, gains: Gains?, file url: URL) throws {
        var box = CGRect(origin: .zero, size: pageSize)
        guard let context = CGContext(url as CFURL, mediaBox: &box, nil) else {
            throw EngineError(message: "Cannot create \(url.path).")
        }
        for page in pages(overview, history: history, gains: gains) {
            let renderer = ImageRenderer(content: page)
            renderer.proposedSize = ProposedViewSize(pageSize)
            renderer.render { _, draw in
                context.beginPDFPage(nil)
                draw(context)
                context.endPDFPage()
            }
        }
        context.closePDF()
    }
}

struct ReportPage: View {
    let overview: Overview
    let number: Int
    let count: Int
    let content: AnyView

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            content
            Spacer(minLength: 0)
            HStack {
                Text("Snapshot \(overview.version) · as of \(overview.date)")
                Spacer()
                Text("Page \(number) of \(count)")
            }
            .font(.system(size: 8))
            .foregroundStyle(Color(white: 0.4))
        }
        .padding(36)
        .frame(width: Report.pageSize.width, height: Report.pageSize.height, alignment: .topLeading)
        .background(Color.white)
        .foregroundStyle(Color(white: 0.1))
        .environment(\.colorScheme, .light)
    }
}

struct ReportBars: View {
    let slices: [Slice]
    let total: Int

    var body: some View {
        let largest = max(slices.map(\.value).max() ?? 1, 1)
        VStack(alignment: .leading, spacing: 5) {
            ForEach(slices) { slice in
                HStack(spacing: 8) {
                    Text(slice.label).frame(width: 190, alignment: .leading).lineLimit(1)
                    GeometryReader { geometry in
                        RoundedRectangle(cornerRadius: 2)
                            .fill(Palette.series(.light))
                            .frame(width: max(geometry.size.width * CGFloat(slice.value) / CGFloat(largest), 1))
                    }
                    .frame(height: 9)
                    Text(Format.percent(slice.value, of: total)).frame(width: 40, alignment: .trailing)
                    Text(Format.money(slice.value)).frame(width: 80, alignment: .trailing)
                }
            }
        }
        .font(.system(size: 9))
        .monospacedDigit()
    }
}

struct ReportTable: View {
    let title: String
    let slices: [Slice]
    let total: Int
    var label: (String) -> String = { $0 }

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title).font(.system(size: 10, weight: .semibold))
            ForEach(slices) { slice in
                HStack {
                    Text(label(slice.label)).lineLimit(1)
                    Spacer()
                    Text(Format.money(slice.value)).fixedSize()
                    Text(Format.percent(slice.value, of: total)).frame(width: 36, alignment: .trailing)
                }
            }
        }
        .font(.system(size: 9))
        .monospacedDigit()
        .frame(maxWidth: .infinity, alignment: .topLeading)
    }
}

struct ReportSummary: View {
    let overview: Overview

    private var status: String {
        guard let reconcile = overview.reconcile, let diff = overview.diff else {
            return "First snapshot."
        }
        if reconcile.reconciled {
            return "Every change since \(diff.from) has been reviewed."
        }
        return "\(reconcile.openItems) of \(reconcile.totalItems) changes since \(diff.from) are not yet reviewed."
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            VStack(alignment: .leading, spacing: 4) {
                Text("Portfolio snapshot").font(.system(size: 11)).foregroundStyle(Color(white: 0.4))
                Text(Format.money(overview.total)).font(.system(size: 30, weight: .semibold)).monospacedDigit()
                Text("As of \(overview.date) · Snapshot \(overview.version)").font(.system(size: 11))
                Text(status).font(.system(size: 10)).foregroundStyle(Color(white: 0.4))
            }

            if let diff = overview.diff {
                VStack(alignment: .leading, spacing: 6) {
                    Text(
                        "Since snapshot \(overview.version - 1) (\(diff.from)): "
                            + "\(Format.money(diff.oldTotal)) then, \(Format.money(diff.newTotal)) now"
                    )
                    .font(.system(size: 10, weight: .semibold))
                    HStack(alignment: .top, spacing: 0) {
                        ReportStat(title: "Bought", value: Format.signed(diff.bought))
                        ReportStat(title: "Sold", value: Format.signed(diff.sold))
                        ReportStat(title: "Reinvested dividends", value: Format.signed(diff.dividends))
                        ReportStat(title: "Price changes", value: Format.signed(diff.price))
                        ReportStat(title: "Cash moved", value: Format.signed(diff.cash))
                        if diff.other != 0 {
                            ReportStat(title: "Other", value: Format.signed(diff.other))
                        }
                    }
                }
            }

            VStack(alignment: .leading, spacing: 8) {
                Text("Allocation by category").font(.system(size: 10, weight: .semibold))
                ReportBars(slices: overview.byCategory.sorted { $0.value > $1.value }, total: overview.total)
            }

            HStack(alignment: .top, spacing: 40) {
                VStack(alignment: .leading, spacing: 14) {
                    ReportTable(title: "By account", slices: overview.byAccount, total: overview.total)
                    ReportTable(
                        title: "By tax treatment", slices: overview.byTaxType, total: overview.total,
                        label: Format.taxType)
                }
                VStack(alignment: .leading, spacing: 14) {
                    ReportTable(title: "By group", slices: overview.byGroup, total: overview.total)
                    ReportTable(title: "By asset class", slices: overview.byAssetClass, total: overview.total)
                }
            }
        }
    }
}

struct ReportStat: View {
    let title: String
    let value: String

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(title).font(.system(size: 8)).foregroundStyle(Color(white: 0.4))
            Text(value).font(.system(size: 11)).monospacedDigit()
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

struct ReportLines: View {
    let title: String
    let overview: Overview
    let lines: [Report.Line]

    var body: some View {
        VStack(alignment: .leading, spacing: 3.5) {
            Text(title).font(.system(size: 12, weight: .semibold)).padding(.bottom, 6)
            ForEach(lines) { line in
                switch line {
                case .account(let account):
                    HStack {
                        Text(account.name).fontWeight(.semibold)
                        Text("\(account.broker) · \(Format.taxType(account.taxType))")
                            .foregroundStyle(Color(white: 0.4))
                        Spacer()
                        Text(Format.money(account.value)).fontWeight(.semibold)
                        Text(Format.percent(account.value, of: overview.total)).frame(width: 36, alignment: .trailing)
                    }
                    .padding(.top, 5)
                case .holding(let holding, _):
                    HStack(spacing: 6) {
                        Text(holding.symbol).frame(width: 44, alignment: .leading)
                        Text(holding.category).frame(maxWidth: .infinity, alignment: .leading).lineLimit(1)
                        Text(holding.shares).frame(width: 62, alignment: .trailing)
                        Text(holding.price).frame(width: 58, alignment: .trailing)
                        Text(Format.money(holding.value)).frame(width: 72, alignment: .trailing)
                        Text(Format.percent(holding.value, of: overview.total)).frame(width: 36, alignment: .trailing)
                    }
                case .change(let item):
                    HStack(spacing: 6) {
                        Text(EventName.title(item.event)).frame(width: 92, alignment: .leading).lineLimit(1)
                        Text(item.account).frame(width: 104, alignment: .leading).lineLimit(1)
                        Text(item.symbol).frame(width: 44, alignment: .leading)
                        Text(item.summary).frame(maxWidth: .infinity, alignment: .leading).lineLimit(1)
                        Text(Format.signed(item.impact)).frame(width: 72, alignment: .trailing)
                    }
                }
            }
        }
        .font(.system(size: 9))
        .monospacedDigit()
    }
}
