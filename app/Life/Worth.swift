import SwiftUI

struct Worth: Equatable {
    let savings: Int
    let home: Int
    let owed: Int
    var total: Int { savings + home - owed }

    init(savings: Int, home: Int, owed: Int) {
        self.savings = savings
        self.home = home
        self.owed = owed
    }

    init(_ year: LifeYear) {
        self.init(savings: year.netWorthToday, home: year.assetsToday + year.owedToday, owed: year.owedToday)
    }

    var rounded: Worth {
        let step = 1_000_000
        let near = { (cents: Int) in Int((Double(cents) / Double(step)).rounded()) * step }
        return Worth(savings: near(savings), home: near(home), owed: near(owed))
    }

    static func text(_ cents: Int) -> String {
        let dollars = Double(abs(cents)) / 100
        let sign = cents < 0 ? "-" : ""
        return sign + (dollars >= 1_000_000 ? String(format: "$%.2fM", dollars / 1_000_000) : String(format: "$%.0fK", dollars / 1_000))
    }
}

extension Life {
    func worth(at age: Int) -> Worth? { steps.last?.years.first { $0.age == age }.map(Worth.init) }
}

struct WorthPart: View {
    let life: Life

    private struct Moment: Identifiable {
        let title: String
        let age: Int
        var id: String { title }
    }

    private var moments: [Moment] {
        let end = Moment(title: "At the end, at \(life.lastAge)", age: life.lastAge)
        guard let retiring = life.retiring else { return [end] }
        let age = life.start(retiring)
        return [Moment(title: "When you retire, at \(age)", age: age), end]
    }

    private var shown: Life? { life.asTicked.first }

    private func total(_ worth: Worth?) -> some View {
        Text(worth.map { Worth.text($0.total) } ?? "–")
            .font(.system(size: 28, weight: .semibold))
            .foregroundStyle(worth == nil ? Color.secondary.opacity(0.5) : (worth?.savings ?? 0) < 0 ? Palette.critical : .primary)
            .frame(maxWidth: .infinity, alignment: .trailing)
    }

    private func amount(_ cents: Int?, none: String = "–") -> some View {
        Text(cents.map { $0 == 0 ? none : Worth.text($0) } ?? "")
            .foregroundStyle((cents ?? 0) < 0 ? Palette.critical : .primary)
            .frame(maxWidth: .infinity, alignment: .trailing)
    }

    private func row(_ title: String, _ plan: Int?, _ ticked: Int?) -> some View {
        GridRow {
            Text(title).foregroundStyle(.secondary)
            amount(plan)
            amount(ticked)
        }
    }

    private func block(_ moment: Moment) -> some View {
        let plan = life.worth(at: moment.age)?.rounded
        let ticked = shown?.worth(at: moment.age)?.rounded
        return Grid(alignment: .leading, horizontalSpacing: 20, verticalSpacing: 6) {
            GridRow {
                Text(moment.title).fontWeight(.semibold)
                Text("Your plan").foregroundStyle(.secondary).frame(maxWidth: .infinity, alignment: .trailing)
                Text("With what you ticked").foregroundStyle(.secondary).frame(maxWidth: .infinity, alignment: .trailing)
            }
            GridRow {
                Text("In all").foregroundStyle(.secondary)
                total(plan)
                total(ticked)
            }
            row("Savings and investments", plan?.savings, ticked?.savings)
            row("Home, if you sold it", plan?.home, ticked?.home)
            GridRow {
                Text("Still owed on it").foregroundStyle(.secondary)
                amount(plan.map { -$0.owed }, none: (plan?.home ?? 0) > 0 ? "nothing" : "–")
                amount(ticked.map { -$0.owed }, none: (ticked?.home ?? 0) > 0 ? "nothing" : "–")
            }
        }
        .lineLimit(1)
        .monospacedDigit()
        .help("Savings and investments, plus what the home is worth, less the mortgage still owed. Before any tax or fees for selling. If the money runs out, savings go below zero")
    }

    private var runsOut: String? {
        let plan = life.steps.last?.runsOut.map { "Your plan's savings run out at \($0)" }
        let ticked = shown?.steps.last?.runsOut.map { "With what you ticked, savings run out at \($0)" }
        let all = [plan, ticked].compactMap { $0 }
        return all.isEmpty ? nil : all.joined(separator: ". ")
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline, spacing: 8) {
                Text("What you'd have").font(.title3).fontWeight(.semibold)
                Text("in today's money").font(.title3).fontWeight(.semibold).foregroundStyle(Palette.good)
                if let runsOut { Text(runsOut).foregroundStyle(Palette.critical).lineLimit(1) }
            }
            SideBySide(minWidth: 480) {
                block(moments[0])
            } trailing: {
                if moments.count > 1 { block(moments[1]) }
            }
        }
    }
}
