import SwiftUI

extension Goal {
    var day: String { Format.snapshotLabel(to, showsAgo: false) }
    var months: Double { max(Double(Format.daysBetween(from, to) ?? 365) / 30.44, 1) }
}

struct GoalPart: View {
    let life: Life
    let goal: Goal


    private func row(_ title: String, _ about: String, _ amount: Int, isTotal: Bool = false) -> some View {
        GridRow {
            VStack(alignment: .leading, spacing: 2) {
                Text(title).fontWeight(isTotal ? .semibold : .regular)
                Text(about).font(.callout).foregroundStyle(.secondary)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .gridColumnAlignment(.leading)
            Text(Format.dollars(amount)).fontWeight(isTotal ? .semibold : .medium)
        }
        .frame(height: 52)
    }

    private var putIn: String {
        "\(Format.dollars(Int(Double(goal.saved) / goal.months))) a month" + (goal.intoRetirement > 0 ? ", with \(LifeText.short(goal.intoRetirement)) of it in your 401(k), match included" : "")
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline, spacing: 12) {
                Text("Goal for \(goal.day): \(LifeText.short(goal.total))").font(.title2).fontWeight(.semibold)
                InfoLabel(
                    title: "Where this comes from",
                    detail: "Your plan, from today to \(goal.day). Anything that starts before then, like a new job, counts from when it starts.\n\n"
                        + "These are the dollars you'd see in your accounts, not today's money.\n\n"
                        + "Your plan moves in whole years from today, and starts each time from what you have now. From October it looks ahead to the end of next year.")
                    .foregroundStyle(.secondary)
            }
            Grid(alignment: .trailing, horizontalSpacing: 28, verticalSpacing: 0) {
                GridRow { Text(" ").font(.callout).padding(.bottom, 6) }
                Divider()
                row("You have now", "in your accounts today", goal.opened)
                Divider()
                row("+ Put in", putIn, goal.saved)
                Divider()
                if goal.once != 0 {
                    row(goal.once > 0 ? "+ One-time money in" : "− One-time money out", "from your plan, such as a wedding or a home", goal.once)
                    Divider()
                }
                row("+ Market", "if it grows as your plan expects", goal.earned)
                Divider()
                row("= Goal", "on \(goal.day)", goal.total, isTotal: true)
            }
            .font(.title3)
            .lineLimit(1)
            Text("You control what you put in. Do that part and you'd have \(LifeText.short(goal.total - goal.earned)) even if the market went nowhere.").fixedSize(horizontal: false, vertical: true)
        }
    }
}
