import Foundation
import MitaskaProxyEngine
import Postbox
import SwiftSignalKit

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
    public init?(endpoint: ProxyEndpoint, catalogueRevision: String) {
        let proxyKind: Kind
        switch endpoint.kind {
        case .mtproto:
            guard let secret = endpoint.secret, let data = Data(hexOrBase64: secret) else { return nil }
            proxyKind = .mtproto(secret: data)
        case .socks5:
            proxyKind = .socks5(username: endpoint.username, password: endpoint.password)
        }
        guard let candidate = MitaskaProxyCandidate(
            id: endpoint.id, host: endpoint.host, port: Int32(endpoint.port),
            kind: proxyKind, sourceID: endpoint.sourceID,
            catalogueRevision: catalogueRevision, checkedAt: endpoint.discoveredAt
        ) else { return nil }
        self = candidate
    }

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

/// Persist a Mitaska-selected proxy through Telegram's normal AccountManager
/// settings pipeline. Telegram's existing network observers then apply the
/// updated shared proxy settings; the Mitaska service never handles message data.
public func applyMitaskaProxyCandidate(
    accountManager: AccountManager<TelegramAccountManagerTypes>,
    candidate: MitaskaProxyCandidate
) -> Signal<Bool, NoError> {
    return updateProxySettingsInteractively(accountManager: accountManager) { current in
        current.replacingActiveServer(with: candidate)
    }
}

private extension Data {
    init?(hexOrBase64 value: String) {
        if value.count.isMultiple(of: 2), value.allSatisfy({ $0.isHexDigit }) {
            var bytes: [UInt8] = []
            var index = value.startIndex
            while index < value.endIndex {
                let next = value.index(index, offsetBy: 2)
                guard let byte = UInt8(value[index..<next], radix: 16) else { return nil }
                bytes.append(byte)
                index = next
            }
            self = Data(bytes)
            return
        }
        guard let decoded = Data(base64Encoded: value) else { return nil }
        self = decoded
    }
}
