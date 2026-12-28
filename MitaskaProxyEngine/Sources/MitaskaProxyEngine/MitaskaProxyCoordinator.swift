import Foundation

public enum MitaskaProxyCoordinatorError: Error {
    case noHealthyCandidates
}

/// Client-side orchestration layer. The host iOS app supplies the closure that
/// applies a selected candidate to Telegram's existing account/network settings.
public actor MitaskaProxyCoordinator {
    private let catalogueClient: ProxyCatalogueClient
    private let selectionPolicy: ProxySelectionPolicy
    private let applySelection: @Sendable (ProxyEndpoint) async throws -> Void
    private var activeEndpointID: String?
    private var failedUntil: [String: Date] = [:]
    private var monitorTask: Task<Void, Never>?

    public init(
        catalogueClient: ProxyCatalogueClient,
        selectionPolicy: ProxySelectionPolicy = ProxySelectionPolicy(),
        applySelection: @escaping @Sendable (ProxyEndpoint) async throws -> Void
    ) {
        self.catalogueClient = catalogueClient
        self.selectionPolicy = selectionPolicy
        self.applySelection = applySelection
    }

    @discardableResult
    public func refreshAndSelect(now: Date = .now) async throws -> ProxyEndpoint {
        let catalogue = try await catalogueClient.fetch(now: now)
        let mapped = Self.map(catalogue.payload.candidates)
        failedUntil = failedUntil.filter { $0.value > now }
        let eligibleEndpoints = mapped.endpoints.filter { failedUntil[$0.id] == nil }
        let eligibleIDs = Set(eligibleEndpoints.map(\.id))
        let eligibleHealth = mapped.health.filter { eligibleIDs.contains($0.endpointID) }
        guard let selected = selectionPolicy.select(
            from: eligibleEndpoints,
            health: eligibleHealth,
            currentEndpointID: activeEndpointID,
            now: now
        ) else {
            throw MitaskaProxyCoordinatorError.noHealthyCandidates
        }

        if selected.id != activeEndpointID {
            try await applySelection(selected)
            activeEndpointID = selected.id
        }
        return selected
    }

    public func clearActiveSelection() {
        activeEndpointID = nil
    }

    /// Starts periodic catalogue refresh while the app is active. The app should
    /// also call connectionDidFail() immediately when Telegram reports proxy failure.
    public func startMonitoring(
        interval: TimeInterval = 300,
        onFailure: (@Sendable (Error) -> Void)? = nil
    ) {
        monitorTask?.cancel()
        let safeInterval = max(30, interval)
        monitorTask = Task { [weak self] in
            while !Task.isCancelled {
                do {
                    _ = try await self?.refreshAndSelect()
                } catch {
                    onFailure?(error)
                }
                try? await Task.sleep(nanoseconds: UInt64(safeInterval * 1_000_000_000))
            }
        }
    }

    public func stopMonitoring() {
        monitorTask?.cancel()
        monitorTask = nil
    }

    /// Call from Telegram's connection-state callback when the active proxy fails.
    /// Clearing the active ID forces immediate selection of the best fresh candidate.
    @discardableResult
    public func connectionDidFail(backoff: TimeInterval = 300) async throws -> ProxyEndpoint {
        if let failedID = activeEndpointID {
            failedUntil[failedID] = Date.now.addingTimeInterval(max(30, backoff))
        }
        activeEndpointID = nil
        return try await refreshAndSelect()
    }


    private static func map(
        _ candidates: [SignedProxyCatalogue.Candidate]
    ) -> (endpoints: [ProxyEndpoint], health: [ProxyHealth]) {
        var endpoints: [ProxyEndpoint] = []
        var health: [ProxyHealth] = []
        for candidate in candidates {
            guard let kind = ProxyEndpoint.Kind(rawValue: candidate.kind),
                  let checkedAt = parseISO8601(candidate.checkedAt),
                  let port = UInt16(exactly: candidate.port) else { continue }
            let endpoint = ProxyEndpoint(
                id: candidate.id,
                kind: kind,
                host: candidate.host,
                port: port,
                secret: candidate.secret,
                username: candidate.username,
                password: candidate.password,
                sourceID: candidate.sourceID,
                discoveredAt: checkedAt
            )
            guard endpoint.hasValidShape else { continue }
            endpoints.append(endpoint)
            health.append(ProxyHealth(
                endpointID: candidate.id,
                checkedAt: checkedAt,
                isReachable: true,
                latencyMilliseconds: candidate.latencyMilliseconds
            ))
        }
        return (endpoints, health)
    }

    private static func parseISO8601(_ value: String) -> Date? {
        let fractional = ISO8601DateFormatter()
        fractional.formatOptions = [.withInternetDateTime, .withFractionalSeconds]
        if let date = fractional.date(from: value) { return date }
        let standard = ISO8601DateFormatter()
        standard.formatOptions = [.withInternetDateTime]
        return standard.date(from: value)
    }
}
