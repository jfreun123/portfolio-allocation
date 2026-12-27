import SwiftUI

struct BirthdayButton: View {
    let life: Life
    let store: Store
    @State private var isAskingBirth = false
    @State private var birth = Date()

    private static let isoDay: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "yyyy-MM-dd"
        formatter.locale = Locale(identifier: "en_US_POSIX")
        return formatter
    }()

    var body: some View {
        let known = BirthdayButton.isoDay.date(from: life.birthDate)
        return Button(known?.formatted(date: .abbreviated, time: .omitted) ?? "Add…") {
            birth = known ?? Calendar.current.date(byAdding: .year, value: -(life.currentAge ?? 25), to: Date()) ?? Date()
            isAskingBirth = true
        }
        .help("Sets your current age. It stays on this Mac")
        .popover(isPresented: $isAskingBirth) {
            VStack(alignment: .leading, spacing: 12) {
                Text("Date of birth").font(.headline)
                DatePicker("Date of birth", selection: $birth, in: ...Date(), displayedComponents: .date)
                    .datePickerStyle(.field)
                    .labelsHidden()
                HStack {
                    Button("Cancel") { isAskingBirth = false }
                    Button("Save") {
                        store.setBirthDate(BirthdayButton.isoDay.string(from: birth))
                        isAskingBirth = false
                    }
                    .keyboardShortcut(.defaultAction)
                }
            }
            .padding(16)
        }
    }
}
