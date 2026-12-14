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
            url: "https://github.com/Provenance-Emu/Core-Gambatte/releases/download/v0.1.1/libgambatte.xcframework.zip",
            checksum: "836861faf8a76e8af7c237791052a804a416fb345ffd337d52f41b2b1a8d01b1"
        )
    ]
)
