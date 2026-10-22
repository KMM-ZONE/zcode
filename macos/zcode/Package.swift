// swift-tools-version: 5.9
// Swift Package Manager manifest for the macos side of zcode. Follows
// Flutter's documented structure for a plugin with no Swift code (pure C
// here) — see https://docs.flutter.dev/packages-and-plugins/swift-package-manager/for-plugin-authors
//
// zcode.podspec is KEPT alongside this (pointing at the same source under
// Sources/zcode/) for apps still on CocoaPods — Flutter plugins are
// expected to support both until CocoaPods is phased out project-wide.
//
// NOT built with real Xcode/SPM tooling in the sandbox this was written
// in. What WAS verified: the C source under Sources/zcode compiles
// cleanly with gcc using the exact header search path configured below.
// Please build this on a Mac before trusting it.

import PackageDescription

let package = Package(
    name: "zcode",
    platforms: [
        .macOS("10.14")
    ],
    products: [
        .library(name: "zcode", targets: ["zcode"])
    ],
    dependencies: [],
    targets: [
        .target(
            name: "zcode",
            dependencies: [],
            cSettings: [
                .headerSearchPath("include/zcode")
            ]
        )
    ]
)
