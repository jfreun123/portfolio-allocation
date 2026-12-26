import SwiftUI
import UniformTypeIdentifiers

struct AccuracyScreen: View {
    let overview: Overview
    var scrolls = true
    @EnvironmentObject private var store: Store
    @State private var isChoosing = false
    @State private var verification: Verification?
    @State private var problem: String?

    private func icon(_ verdict: String) -> (name: String, color: Color) {
        switch verdict {
        case "pass": return ("checkmark.circle.fill", Palette.good)
        case "warn": return ("exclamationmark.triangle.fill", Palette.warning)
        default: return ("xmark.octagon.fill", Palette.critical)
        }
    }

    private func word(_ verdict: String) -> String {
        switch verdict {
        case "pass": return "Passed"
        case "warn": return "Look at"
        default: return "Failed"
        }
    }

    var body: some View {
        MaybeScroll(enabled: scrolls) {
            VStack(alignment: .leading, spacing: 28) {
                VStack(alignment: .leading, spacing: 6) {
                    Text("Accuracy checks for \(Format.snapshotLabel(overview.date))").font(.title2)
                        .fontWeight(.semibold)
                    Text(
                        "Run on every snapshot. A failure means numbers disagree and should not be trusted until "
                            + "resolved; a \"look at\" is unusual but not wrong."
                    )
                    .foregroundStyle(.secondary)
                }
                VStack(alignment: .leading, spacing: 14) {
                    ForEach(overview.audit.checks) { check in
                        HStack(alignment: .firstTextBaseline, spacing: 12) {
                            Image(systemName: icon(check.verdict).name)
                                .foregroundStyle(icon(check.verdict).color)
                                .frame(width: 22)
                            Text(word(check.verdict)).frame(width: 70, alignment: .leading)
                                .foregroundStyle(.secondary)
                            VStack(alignment: .leading, spacing: 3) {
                                Text(check.name).fontWeight(.medium)
                                Text(check.detail).foregroundStyle(.secondary).textSelection(.enabled)
                            }
                        }
                        .font(.title3)
                    }
                }

                Divider()
                VStack(alignment: .leading, spacing: 10) {
                    Text("Check against a broker's own file").font(.title2).fontWeight(.semibold)
                    Text(
                        "Download a positions export from Schwab or Fidelity and choose it here. Every position is "
                            + "compared with the stored snapshot: share counts must match exactly, and prices only "
                            + "roughly, since the two were read at different moments. Nothing is imported."
                    )
                    .foregroundStyle(.secondary)
                    Button("Choose a positions export…") { isChoosing = true }
                        .help("Compare this snapshot with a broker's file, line by line. Nothing is imported")
                    if let problem {
                        Text(problem).foregroundStyle(Palette.critical)
                    }
                    if let verification {
                        let clean = verification.mismatches.isEmpty
                        Label(
                            clean
                                ? "All \(verification.positionsChecked) positions in the \(verification.source) file "
                                    + "match the \(verification.snapshotDate) snapshot"
                                : "\(verification.mismatches.count) of \(verification.positionsChecked) positions differ "
                                    + "from the \(verification.snapshotDate) snapshot",
                            systemImage: clean ? "checkmark.circle.fill" : "xmark.octagon.fill"
                        )
                        .font(.title3)
                        .foregroundStyle(clean ? Palette.good : Palette.critical)
                        if verification.fileDate != verification.snapshotDate {
                            Text(
                                "The file is dated \(verification.fileDate), so only share counts and missing "
                                    + "positions were compared."
                            )
                            .foregroundStyle(.secondary)
                        }
                        ForEach(verification.mismatches) { mismatch in
                            HStack(spacing: 12) {
                                Text(mismatch.account).frame(width: 190, alignment: .leading).lineLimit(1)
                                Text(mismatch.symbol).frame(width: 80, alignment: .leading).fontWeight(.medium)
                                Text(mismatch.what).frame(maxWidth: .infinity, alignment: .leading)
                                Text("snapshot \(mismatch.inSnapshot)").frame(width: 190, alignment: .trailing)
                                Text("file \(mismatch.inFile)").frame(width: 190, alignment: .trailing)
                            }
                            .monospacedDigit()
                        }
                    }
                }
            }
            .padding(24)
            .frame(maxWidth: .infinity, alignment: .leading)
        }
        .fileImporter(isPresented: $isChoosing, allowedContentTypes: [.commaSeparatedText, .plainText]) { result in
            guard case .success(let url) = result else { return }
            do {
                verification = try Engine.verify(dataDirectory: store.dataDirectory, path: url.path)
                problem = nil
            } catch {
                verification = nil
                problem = error.localizedDescription
            }
        }
    }
}
