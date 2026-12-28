import SwiftUI

enum Anchors {
    static let isOn = CommandLine.arguments.contains("--anchors")
    nonisolated(unsafe) static var found: [String: Int] = [:]

    static func note(_ name: String, _ frame: CGRect) -> Color {
        found[name] = Int(frame.minY.rounded())
        return .clear
    }
}

extension View {
    @ViewBuilder func anchored(_ name: String) -> some View {
        if Anchors.isOn {
            background(GeometryReader { Anchors.note(name, $0.frame(in: .global)) })
        } else {
            self
        }
    }
}
