import Foundation
#if canImport(CryptoKit)
import CryptoKit
#elseif canImport(Crypto)
import Crypto
#endif
#if canImport(FoundationNetworking)
import FoundationNetworking
#endif

public struct SignedProxyCatalogue: Decodable, Sendable {
    public struct Payload: Codable, Sendable {
        public let schema: Int
        public let generatedAt: String
        public let maxAgeSeconds: Int
        public let candidates: [Candidate]

        enum CodingKeys: String, CodingKey {
            case schema
            case generatedAt = "generated_at"
            case maxAgeSeconds = "max_age_seconds"
            case candidates
        }
    }

    public struct Candidate: Codable, Sendable {
        public let id: String
        public let kind: String
        public let host: String
        public let port: Int
        public let secret: String?
        public let username: String?
        public let password: String?
        public let sourceID: String
        public let region: String?
        public let latencyMilliseconds: Int
        public let checkedAt: String

        enum CodingKeys: String, CodingKey {
            case id, kind, host, port, secret, username, password, region
            case sourceID = "source_id"
            case latencyMilliseconds = "latency_ms"
            case checkedAt = "checked_at"
        }
    }

    public let payload: Payload
    public let signature: String
    public let keyID: String
    public let algorithm: String

    enum CodingKeys: String, CodingKey {
        case payload, signature, algorithm
        case keyID = "key_id"
    }
}

public enum ProxyCatalogueError: Error {
    case invalidKey
    case invalidSignature
    case unsupportedAlgorithm
    case staleCatalogue
    case invalidCandidate
    case badResponse
}

/// Fetches the Mitaska catalogue and verifies its Ed25519 signature using a
/// public key pinned in the app build/configuration. Never trust a key delivered
/// by the same catalogue response as the signature being verified.
public struct ProxyCatalogueClient: Sendable {
    private let endpoint: URL
    private let pinnedPublicKey: Data
    private let session: URLSession

    public init(endpoint: URL, pinnedEd25519PublicKey: Data, session: URLSession = .shared) {
        self.endpoint = endpoint
        self.pinnedPublicKey = pinnedEd25519PublicKey
        self.session = session
    }

    public func fetch(now: Date = .now) async throws -> SignedProxyCatalogue {
        var request = URLRequest(url: endpoint)
        request.timeoutInterval = 15
        request.cachePolicy = .reloadIgnoringLocalCacheData
        let (data, response) = try await session.data(for: request)
        guard let response = response as? HTTPURLResponse,
              (200..<300).contains(response.statusCode) else {
            throw ProxyCatalogueError.badResponse
        }

        let catalogue = try JSONDecoder().decode(SignedProxyCatalogue.self, from: data)
        guard catalogue.algorithm == "Ed25519" else {
            throw ProxyCatalogueError.unsupportedAlgorithm
        }
        let key: Curve25519.Signing.PublicKey
        do {
            key = try Curve25519.Signing.PublicKey(rawRepresentation: pinnedPublicKey)
        } catch {
            throw ProxyCatalogueError.invalidKey
        }
        guard let signature = Data(base64Encoded: catalogue.signature) else {
            throw ProxyCatalogueError.invalidKey
        }
        let expectedKeyID = SHA256.hash(data: pinnedPublicKey)
            .prefix(8).map { String(format: "%02x", $0) }.joined()
        guard catalogue.keyID == expectedKeyID else {
            throw ProxyCatalogueError.invalidKey
        }

        let canonical = try Self.canonicalPayload(catalogue.payload)
        guard key.isValidSignature(signature, for: canonical) else {
            throw ProxyCatalogueError.invalidSignature
        }

        guard catalogue.payload.schema == 1,
              catalogue.payload.maxAgeSeconds > 0,
              let generatedAt = ISO8601DateFormatter().date(from: catalogue.payload.generatedAt),
              now.timeIntervalSince(generatedAt) <= TimeInterval(catalogue.payload.maxAgeSeconds),
              now.timeIntervalSince(generatedAt) >= -60 else {
            throw ProxyCatalogueError.staleCatalogue
        }

        for candidate in catalogue.payload.candidates {
            guard (1...65535).contains(candidate.port),
                  !candidate.host.isEmpty,
                  !candidate.host.contains("/"),
                  candidate.latencyMilliseconds >= 0,
                  candidate.kind == "mtproto" ? (candidate.secret?.isEmpty == false) : candidate.kind == "socks5" else {
                throw ProxyCatalogueError.invalidCandidate
            }
        }
        return catalogue
    }

    private static func canonicalPayload(_ payload: SignedProxyCatalogue.Payload) throws -> Data {
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.sortedKeys, .withoutEscapingSlashes]
        return try encoder.encode(payload)
    }
}
