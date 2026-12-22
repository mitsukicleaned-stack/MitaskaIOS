import Foundation

/// A validated candidate received from Mitaska's signed proxy catalogue.
/// This type deliberately maps into Telegram's existing proxy settings model;
/// it does not introduce a second networking stack.
public struct MitaskaProxyCandidate: Equatable {
    public enum Kind: Equatable {
        case mtproto(secret: Data)
        case socks5(username: String?, password: String?)
    }

    public let id: String
    public let host: String
    public let port: Int32
    public let kind: Kind
    public let sourceID: String
    public let catalogueRevision: String
    public let checkedAt: Date

    public init?(id: String, host: String, port: Int32, kind: Kind,
                 sourceID: String, catalogueRevision: String, checkedAt: Date) {
        let normalizedHost = host.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !id.isEmpty,
              !normalizedHost.isEmpty,
              !normalizedHost.contains("/"),
              !normalizedHost.contains("@"),
              !normalizedHost.contains(" "),
              (1...65535).contains(port),
              !sourceID.isEmpty,
              !catalogueRevision.isEmpty else {
            return nil
        }
        if case let .mtproto(secret) = kind, secret.isEmpty {
            return nil
        }
        self.id = id
        self.host = normalizedHost
        self.port = port
        self.kind = kind
        self.sourceID = sourceID
        self.catalogueRevision = catalogueRevision
        self.checkedAt = checkedAt
    }

    /// Converts a catalogue entry into Telegram's first-party networking model.
    /// Secrets are kept in memory only; callers must not log or expose this value.
    public var telegramProxySettings: ProxyServerSettings {
        let connection: ProxyServerConnection
        switch kind {
        case let .mtproto(secret):
            connection = .mtp(secret: secret)
        case let .socks5(username, password):
            connection = .socks5(username: username, password: password)
        }
        return ProxyServerSettings(host: host, port: port, connection: connection)
    }
}

/// Applies a candidate to an existing Telegram proxy configuration without
/// discarding the user's saved manual servers or call-routing preference.
public extension ProxySettings {
    func replacingActiveServer(with candidate: MitaskaProxyCandidate) -> ProxySettings {
        var updated = self
        let server = candidate.telegramProxySettings
        if !updated.servers.contains(server) {
            updated.servers.insert(server, at: 0)
        }
        updated.activeServer = server
        updated.enabled = true
        return updated
    }
}
