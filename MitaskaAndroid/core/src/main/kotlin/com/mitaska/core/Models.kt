package com.mitaska.core

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

@Serializable
data class CatalogueEnvelope(
    val payload: CataloguePayload,
    val signature: String,
    @SerialName("key_id") val keyId: String,
    val algorithm: String
)

@Serializable
data class CataloguePayload(
    val schema: Int,
    @SerialName("generated_at") val generatedAt: String,
    @SerialName("max_age_seconds") val maxAgeSeconds: Int,
    val candidates: List<ProxyCandidate>
)

@Serializable
data class ProxyCandidate(
    val id: String,
    val kind: String,
    val host: String,
    val port: Int,
    val secret: String? = null,
    val username: String? = null,
    val password: String? = null,
    @SerialName("source_id") val sourceId: String,
    val region: String? = null,
    @SerialName("latency_ms") val latencyMs: Int,
    @SerialName("checked_at") val checkedAt: String
)

sealed class CatalogueException(message: String) : Exception(message) {
    class InvalidKey : CatalogueException("Pinned signing key is invalid")
    class InvalidSignature : CatalogueException("Catalogue signature is invalid")
    class UnsupportedAlgorithm : CatalogueException("Unsupported signature algorithm")
    class Expired : CatalogueException("Catalogue is expired or from the future")
    class InvalidCandidate : CatalogueException("Catalogue contains an invalid proxy candidate")
    class InvalidPayload : CatalogueException("Catalogue payload is malformed")
}
