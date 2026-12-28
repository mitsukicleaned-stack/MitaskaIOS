import Foundation

public struct ProxySelectionPolicy: Sendable {
    public var maximumHealthAge: TimeInterval
    public var maximumConsecutiveFailures: Int
    /// Require a meaningful improvement before switching away from a healthy current proxy.
    public var switchImprovementRatio: Double

    public init(maximumHealthAge: TimeInterval = 180,
                maximumConsecutiveFailures: Int = 2,
                switchImprovementRatio: Double = 0.25) {
        self.maximumHealthAge = maximumHealthAge
        self.maximumConsecutiveFailures = maximumConsecutiveFailures
        self.switchImprovementRatio = switchImprovementRatio
    }

    public func select(
        from endpoints: [ProxyEndpoint],
        health: [ProxyHealth],
        currentEndpointID: String? = nil,
        now: Date = .now
    ) -> ProxyEndpoint? {
        let healthByID = Dictionary(health.map { ($0.endpointID, $0) },
                                    uniquingKeysWith: { first, second in
                                        first.checkedAt >= second.checkedAt ? first : second
                                    })
        let candidates = endpoints.compactMap { endpoint -> (ProxyEndpoint, Int)? in
            guard endpoint.hasValidShape,
                  let status = healthByID[endpoint.id],
                  status.isReachable,
                  status.consecutiveFailures < maximumConsecutiveFailures,
                  now.timeIntervalSince(status.checkedAt) <= maximumHealthAge,
                  let latency = status.latencyMilliseconds,
                  latency >= 0 else { return nil }
            return (endpoint, latency)
        }.sorted { lhs, rhs in
            if lhs.1 != rhs.1 { return lhs.1 < rhs.1 }
            return lhs.0.id < rhs.0.id
        }

        guard let best = candidates.first else { return nil }
        guard let currentEndpointID,
              let current = candidates.first(where: { $0.0.id == currentEndpointID }) else {
            return best.0
        }
        if current.1 == 0 { return current.0 }
        let improvement = Double(current.1 - best.1) / Double(current.1)
        return improvement >= switchImprovementRatio ? best.0 : current.0
    }
}
