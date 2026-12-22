import Foundation

/// Implementations must fetch only from explicitly configured, trusted catalog URLs.
/// Do not crawl arbitrary user-supplied URLs or probe arbitrary network destinations.
public protocol ProxySource: Sendable {
    var identifier: String { get }
    func discover() async throws -> [ProxyEndpoint]
}

/// The iOS integration should implement this using Telegram's own connection stack,
/// so a successful check means Telegram is reachable through this proxy.
public protocol TelegramProxyHealthChecking: Sendable {
    func check(_ endpoint: ProxyEndpoint) async -> ProxyHealth
}

public struct ProxyCatalogSnapshot: Sendable {
    public let generatedAt: Date
    public let endpoints: [ProxyEndpoint]
    public let health: [ProxyHealth]

    public init(generatedAt: Date = .now, endpoints: [ProxyEndpoint], health: [ProxyHealth]) {
        self.generatedAt = generatedAt
        self.endpoints = endpoints
        self.health = health
    }
}

/// Orchestrates configured sources. Persistence and scheduling belong to the service layer.
public struct ProxyDiscoveryCoordinator: Sendable {
    private let sources: [any ProxySource]

    public init(sources: [any ProxySource]) { self.sources = sources }

    public func discover() async -> [ProxyEndpoint] {
        await withTaskGroup(of: [ProxyEndpoint].self, returning: [ProxyEndpoint].self) { group in
            for source in sources {
                group.addTask {
                    do { return try await source.discover() }
                    catch { return [] }
                }
            }
            var byID: [String: ProxyEndpoint] = [:]
            for await endpoints in group {
                for endpoint in endpoints where endpoint.hasValidShape {
                    byID[endpoint.id] = endpoint
                }
            }
            return Array(byID.values)
        }
    }
}
