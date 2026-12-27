// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "Portfolio",
    platforms: [.macOS(.v14)],
    targets: [
        .target(
            name: "PortfolioEngine",
            path: "src",
            exclude: ["cli", "bench"],
            publicHeadersPath: "capi/include",
            cxxSettings: [.headerSearchPath(".")]
        ),
        .executableTarget(
            name: "PortfolioApp",
            dependencies: ["PortfolioEngine"],
            path: "app"
        ),
        .testTarget(
            name: "PortfolioAppTests",
            dependencies: ["PortfolioApp"],
            path: "tests/app"
        ),
    ],
    cxxLanguageStandard: .cxx2b
)
