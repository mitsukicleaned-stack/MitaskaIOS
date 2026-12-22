import XCTest
@testable import TelegramCore

final class MitaskaProxyCandidateTests: XCTestCase {
    func testMapsMTProtoCandidateToNativeSettings() throws {
        let candidate = try XCTUnwrap(MitaskaProxyCandidate(
            id: "candidate-1",
            host: "proxy.example",
            port: 443,
            kind: .mtproto(secret: Data([1, 2, 3])),
            sourceID: "catalog-a",
            catalogueRevision: "42",
            checkedAt: Date()
        ))

        let settings = candidate.telegramProxySettings
        XCTAssertEqual(settings.host, "proxy.example")
        XCTAssertEqual(settings.port, 443)
        if case let .mtp(secret) = settings.connection {
            XCTAssertEqual(secret, Data([1, 2, 3]))
        } else {
            XCTFail("Expected MTProto settings")
        }
    }

    func testRejectsInvalidHostAndPort() {
        XCTAssertNil(MitaskaProxyCandidate(
            id: "bad-host", host: "https://example.com", port: 443,
            kind: .socks5(username: nil, password: nil), sourceID: "catalog",
            catalogueRevision: "1", checkedAt: Date()
        ))
        XCTAssertNil(MitaskaProxyCandidate(
            id: "bad-port", host: "proxy.example", port: 70000,
            kind: .socks5(username: nil, password: nil), sourceID: "catalog",
            catalogueRevision: "1", checkedAt: Date()
        ))
    }

    func testReplacingActiveServerPreservesExistingServersAndCallPreference() throws {
        let existing = ProxyServerSettings(host: "old.example", port: 443,
                                           connection: .socks5(username: nil, password: nil))
        let initial = ProxySettings(enabled: false, servers: [existing],
                                    activeServer: nil, useForCalls: true)
        let candidate = try XCTUnwrap(MitaskaProxyCandidate(
            id: "new", host: "new.example", port: 443,
            kind: .socks5(username: nil, password: nil), sourceID: "catalog",
            catalogueRevision: "2", checkedAt: Date()
        ))

        let updated = initial.replacingActiveServer(with: candidate)
        XCTAssertTrue(updated.enabled)
        XCTAssertEqual(updated.activeServer, candidate.telegramProxySettings)
        XCTAssertTrue(updated.servers.contains(existing))
        XCTAssertTrue(updated.useForCalls)
    }
}
