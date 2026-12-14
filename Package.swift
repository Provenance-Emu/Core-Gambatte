// swift-tools-version:6.0
import PackageDescription

// Release manifest. Each release's tag points this at that release's archive and
// checksum (on a commit that sits on no branch), so depend on a version tag, not on
// a branch.
let package = Package(
    name: "Core-Gambatte",
    platforms: [.iOS(.v17), .tvOS(.v17), .macOS(.v14), .macCatalyst(.v17), .visionOS(.v1), .watchOS(.v9)],
    products: [.library(name: "libgambatte", targets: ["libgambatte"])],
    targets: [
        .binaryTarget(
            name: "libgambatte",
            url: "https://github.com/Provenance-Emu/Core-Gambatte/releases/download/v0.1.0/libgambatte.xcframework.zip",
            checksum: "480da0a54815369a05db70fc81ce0d3ccd4729dc99bb26366d561e68fcbe498b"
        )
    ]
)
