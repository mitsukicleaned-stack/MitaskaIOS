import XCTest
@testable import MitaskaProxyEngine

final class ProxySelectionPolicyTests: XCTestCase {
    private func endpoint(_ id: String) -> ProxyEndpoint {
        ProxyEndpoint(id: id, kind: .mtproto, host: "proxy.example", port: 443,
                      secret: "test-secret", sourceID: "test")
    }

    func testSelectsFastestFreshReachableEndpoint() {
        let now = Date()
        let endpoints = [endpoint("slow"), endpoint("fast"), endpoint("dead")]
        let health = [
            ProxyHealth(endpointID: "slow", checkedAt: now, isReachable: true, latencyMilliseconds: 90),
            ProxyHealth(endpointID: "fast", checkedAt: now, isReachable: true, latencyMilliseconds: 35),
            ProxyHealth(endpointID: "dead", checkedAt: now, isReachable: false, latencyMilliseconds: nil)
        ]
        XCTAssertEqual(ProxySelectionPolicy().select(from: endpoints, health: health, now: now)?.id, "fast")
    }

    func testRejectsStaleHealth() {
        let now = Date()
        let old = ProxyHealth(endpointID: "old", checkedAt: now.addingTimeInterval(-600),
                              isReachable: true, latencyMilliseconds: 10)
        XCTAssertNil(ProxySelectionPolicy().select(from: [endpoint("old")], health: [old], now: now))
    }

    func testAvoidsSwitchingForSmallLatencyDifference() {
        let now = Date()
        let endpoints = [endpoint("current"), endpoint("slightly-faster")]
        let health = [
            ProxyHealth(endpointID: "current", checkedAt: now, isReachable: true, latencyMilliseconds: 80),
            ProxyHealth(endpointID: "slightly-faster", checkedAt: now, isReachable: true, latencyMilliseconds: 72)
        ]
        XCTAssertEqual(ProxySelectionPolicy().select(from: endpoints, health: health,
                                                     currentEndpointID: "current", now: now)?.id, "current")
    }
}
