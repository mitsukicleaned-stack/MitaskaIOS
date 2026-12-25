// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "MitaskaProxyEngine",
    platforms: [.iOS(.v15), .macOS(.v12)],
    products: [.library(name: "MitaskaProxyEngine", targets: ["MitaskaProxyEngine"])],
    targets: [
        .target(name: "MitaskaProxyEngine"),
        .testTarget(name: "MitaskaProxyEngineTests", dependencies: ["MitaskaProxyEngine"])
    ]
)
