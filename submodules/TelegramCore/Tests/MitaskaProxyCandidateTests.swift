import XCTest
@testable import TelegramCore
import MitaskaProxyEngine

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

    func testConvertsEngineMTProtoEndpointIntoTelegramCandidate() throws {
        let endpoint = ProxyEndpoint(
            id: "engine-mtproto", kind: .mtproto, host: "proxy.example", port: 443,
            secret: "aabbccdd", sourceID: "feed", discoveredAt: Date()
        )
        let candidate = try XCTUnwrap(MitaskaProxyCandidate(endpoint: endpoint, catalogueRevision: "7"))
        if case let .mtp(secret) = candidate.telegramProxySettings.connection {
            XCTAssertEqual(secret, Data([0xaa, 0xbb, 0xcc, 0xdd]))
        } else {
            XCTFail("Expected native MTProto connection")
        }
    }

    func testConvertsEngineSocksEndpointIntoTelegramCandidate() throws {
        let endpoint = ProxyEndpoint(
            id: "engine-socks", kind: .socks5, host: "socks.example", port: 1080,
            username: "user", password: "pass", sourceID: "feed", discoveredAt: Date()
        )
        let candidate = try XCTUnwrap(MitaskaProxyCandidate(endpoint: endpoint, catalogueRevision: "7"))
        if case let .socks5(username, password) = candidate.telegramProxySettings.connection {
            XCTAssertEqual(username, "user")
            XCTAssertEqual(password, "pass")
        } else {
            XCTFail("Expected native SOCKS5 connection")
        }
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
