import SwiftUI

struct AddDecisionMenu: View {
    let life: Life
    let add: (String) -> Void

    private func isNew(_ template: String) -> Bool { !life.isAdded(template) }

    var body: some View {
        Menu("Add a decision") {
            Section("Not in your plan yet") {
                ForEach(life.templates.filter { isNew($0) && life.canAdd($0) }, id: \.self) { template in
                    Button(template) { add(template) }
                }
            }
            Section("Already in your plan") {
                ForEach(life.templates.filter { !isNew($0) }, id: \.self) { template in
                    Button { add(template) } label: {
                        Label(life.canAdd(template) ? "\(template), add another" : template, systemImage: "checkmark")
                    }
                    .disabled(!life.canAdd(template))
                }
            }
        }
        .fixedSize()
        .help("Pick the closest one; everything about it can be changed")
    }
}

struct DecisionList: View {
    let life: Life
    let store: Store
    let color: Color
    @Binding var opened: String

    private var headings: some View {
        HStack(alignment: .bottom, spacing: 12) {
            Color.clear.frame(width: 214, height: 1)
            Text("Starts").frame(width: 48, alignment: .trailing)
            Text("Ends").frame(width: 58, alignment: .leading)
            Text("At \(life.lastAge),\ntoday's money")
                .multilineTextAlignment(.trailing)
                .frame(maxWidth: .infinity, alignment: .trailing)
        }
        .font(.caption)
        .foregroundStyle(.secondary)
        .padding(.horizontal, 10)
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            HStack {
                Text("Your decisions").font(.title2).fontWeight(.semibold)
                Spacer()
                AddDecisionMenu(life: life) { if let name = store.addDecision($0) { opened = name } }
            }
            .padding(.bottom, 6)
            headings
            DecisionRow(life: life, store: store, color: color, decision: nil, step: life.steps.first, opened: $opened)
            Divider()
            ExpectedRow(life: life, color: color, opened: $opened)
            ForEach(life.inOrder) { decision in
                Divider()
                DecisionRow(
                    life: life, store: store, color: color, decision: decision, step: life.steps.dropFirst().first { $0.decision == decision.name },
                    opened: $opened)
            }
        }
    }
}

private struct ExpectedRow: View {
    let life: Life
    let color: Color
    @Binding var opened: String

    var body: some View {
        Button { opened = Life.expected } label: {
            HStack(spacing: 12) {
                Image(systemName: "person.circle.fill").font(.title2).foregroundStyle(color).frame(width: 26, height: 26)
                HStack(spacing: 6) {
                    Text(Life.expectedTitle).fontWeight(.medium)
                    if let kind = life.bet(on: Life.expected) { BetMark(kind: kind) }
                }
                Spacer(minLength: 0)
                Text("\(LifeText.percent(life.value("growth") ?? 0)) growth, \(LifeText.percent(life.inflation)) inflation").font(.callout).foregroundStyle(.secondary)
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .help("What you expect of growth, inflation and the rest. See and change them")
        .font(.title3)
        .monospacedDigit()
        .lineLimit(1)
        .padding(.horizontal, 10)
        .frame(height: 42)
        .background(RoundedRectangle(cornerRadius: 8).fill(opened == Life.expected ? color.opacity(0.18) : .clear))
    }
}

private struct DecisionRow: View {
    let life: Life
    let store: Store
    let color: Color
    let decision: Decision?
    let step: LifeStep?
    @Binding var opened: String

    private var name: String { decision?.name ?? "" }
    private var isOpen: Bool { opened == name }

    @ViewBuilder private var toggle: some View {
        if let decision {
            Button {
                store.setLife("decision", decision.name, "on", decision.isOn ? "0" : "1")
            } label: {
                Image(systemName: decision.isOn ? "checkmark.circle.fill" : "circle")
                    .font(.title2)
                    .foregroundStyle(decision.isOn ? color : Color.secondary)
                    .frame(width: 26, height: 26)
                    .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .help(decision.isOn ? "Take this off your path" : "Put this on your path")
        } else {
            Image(systemName: "person.circle.fill").font(.title2).foregroundStyle(color).frame(width: 26, height: 26)
        }
    }

    @ViewBuilder private var age: some View {
        if let decision {
            StartAgeField(life: life, edit: DecisionEdit(store: store, decision: decision), fontSize: 15).help("The age this starts")
        } else {
            EditCell(
                text: LifeText.written(life.value("current_age"), .age), prompt: LifeText.written(life.ageFromBirth, .age), width: 48,
                isWholeNumber: true, fontSize: 15
            ) { store.setLife("base", "", "current_age", $0) }
            .help("Your age, from your date of birth. Type another to try it, or clear it to go back")
        }
    }

    private var ends: some View {
        let ending = life.ending(decision)
        return Text(ending.text)
            .font(ending.text.count > 3 ? .callout : .title3)
            .foregroundStyle(.secondary)
            .frame(width: 58, alignment: .leading)
            .help(ending.help)
    }

    var body: some View {
        HStack(spacing: 12) {
            toggle
            Button { opened = name } label: {
                HStack(spacing: 6) {
                    Text(decision?.name ?? Life.nowTitle).fontWeight(.medium)
                    if let kind = life.bet(on: decision?.name ?? "") { BetMark(kind: kind) }
                }
                .frame(width: 176, alignment: .leading).contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .help("See and change this")
            age.frame(width: 48)
            ends
            Button { opened = name } label: {
                HStack(spacing: 6) {
                    Spacer(minLength: 0)
                    if let decision, !decision.warning.isEmpty {
                        Image(systemName: "exclamationmark.triangle.fill")
                            .font(.callout)
                            .foregroundStyle(Palette.warning)
                            .help(decision.warning)
                    }
                    if let step { Outcome(life: life, step: step) }
                }
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
        }
        .font(.title3)
        .monospacedDigit()
        .lineLimit(1)
        .padding(.horizontal, 10)
        .frame(height: 42)
        .anchored("decision:" + name)
        .background(RoundedRectangle(cornerRadius: 8).fill(isOpen ? color.opacity(0.18) : .clear))
        .opacity(decision?.isOn == false && !isOpen ? 0.6 : 1)
    }
}

private struct Outcome: View {
    let life: Life
    let step: LifeStep

    private var isFirst: Bool { step.decision.isEmpty }

    private var isLater: Bool {
        !isFirst && (life.start(step) > life.lastAge || life.start(step) == life.lastAge && life.difference(step) == 0)
    }

    private var text: String {
        if isFirst { return step.runsOut.map { "$0 at \($0)" } ?? LifeText.short(step.ending) }
        if isLater { return "after \(life.lastAge)" }
        guard let difference = life.difference(step) else { return "" }
        return difference == 0 ? "no change" : (difference > 0 ? "+" : "") + LifeText.short(difference)
    }

    private var help: String {
        if isFirst { return "Where you end up if nothing changes" }
        if isLater { return "This makes no difference by the last age shown. Raise Look ahead to age, under \(Life.expectedTitle), to see it" }
        return life.breaksPlan(step) ? "Without this, your money wouldn't run out" : "How much more or less you end up with than the same plan without this"
    }

    var body: some View {
        let isBad = isFirst ? step.runsOut != nil : life.breaksPlan(step)
        Text(text).foregroundStyle(isBad ? Palette.critical : isFirst ? .primary : .secondary).help(help)
    }
}
