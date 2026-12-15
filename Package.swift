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
            url: "https://github.com/Provenance-Emu/Core-Gambatte/releases/download/v0.2.0/libgambatte.xcframework.zip",
            checksum: "99cbe5ad534ef01ca86e51aa46137f2f4fb14b92c55cb0a7e7ea4a9e56e1364a"
        )
    ]
)
