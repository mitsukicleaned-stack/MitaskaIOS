import Foundation

/// A proxy candidate discovered from a configured source.
/// Secrets are intentionally excluded from descriptions and must never be logged.
public struct ProxyEndpoint: Identifiable, Hashable, Sendable {
    public enum Kind: String, Codable, Sendable { case mtproto, socks5 }

    public let id: String
    public let kind: Kind
    public let host: String
    public let port: UInt16
    public let secret: String?
    public let username: String?
    public let password: String?
    public let sourceID: String
    public let discoveredAt: Date

    public init(
        id: String, kind: Kind, host: String, port: UInt16,
        secret: String? = nil, username: String? = nil, password: String? = nil,
        sourceID: String, discoveredAt: Date = .now
    ) {
        self.id = id
        self.kind = kind
        self.host = host
        self.port = port
        self.secret = secret
        self.username = username
        self.password = password
        self.sourceID = sourceID
        self.discoveredAt = discoveredAt
    }

    public var hasValidShape: Bool {
        guard !host.isEmpty, !host.contains("/"), port > 0 else { return false }
        switch kind {
        case .mtproto: return secret?.isEmpty == false
        case .socks5: return true
        }
    }
}

public struct ProxyHealth: Sendable {
    public let endpointID: String
    public let checkedAt: Date
    public let isReachable: Bool
    /// End-to-end latency to the configured Telegram connectivity check, in milliseconds.
    public let latencyMilliseconds: Int?
    public let consecutiveFailures: Int

    public init(endpointID: String, checkedAt: Date = .now, isReachable: Bool,
                latencyMilliseconds: Int?, consecutiveFailures: Int = 0) {
        self.endpointID = endpointID
        self.checkedAt = checkedAt
        self.isReachable = isReachable
        self.latencyMilliseconds = latencyMilliseconds
        self.consecutiveFailures = consecutiveFailures
    }
}
