package com.mitaska.core

import kotlinx.serialization.json.*
import kotlinx.serialization.json.encodeToJsonElement
import java.security.MessageDigest
import java.time.Instant
import java.util.Base64
import net.i2p.crypto.eddsa.EdDSAEngine
import net.i2p.crypto.eddsa.EdDSAPublicKey
import net.i2p.crypto.eddsa.spec.EdDSANamedCurveTable
import net.i2p.crypto.eddsa.spec.EdDSAPublicKeySpec

/**
 * Verifies the backend's Ed25519 signature against a public key pinned in the
 * application. Never trust a key supplied by the catalogue being verified.
 *
 * The backend signs compact JSON with recursively sorted object keys. Catalogue
 * schema 1 contains only strings, integers, arrays, objects and null values.
 */
class CatalogueVerifier(
    private val pinnedPublicKeyBase64: String,
    private val now: () -> Instant = { Instant.now() }
) {
    fun verify(envelope: CatalogueEnvelope): CataloguePayload {
        if (envelope.algorithm != "Ed25519") throw CatalogueException.UnsupportedAlgorithm()
        val rawKey = try {
            Base64.getDecoder().decode(pinnedPublicKeyBase64)
        } catch (_: IllegalArgumentException) {
            throw CatalogueException.InvalidKey()
        }
        if (rawKey.size != 32) throw CatalogueException.InvalidKey()

        val expectedKeyId = MessageDigest.getInstance("SHA-256")
            .digest(rawKey).take(8).joinToString("") { "%02x".format(it) }
        if (!expectedKeyId.equals(envelope.keyId, ignoreCase = true)) {
            throw CatalogueException.InvalidKey()
        }

        val publicKey = try {
            val curve = EdDSANamedCurveTable.getByName("Ed25519")
                ?: throw IllegalStateException("Ed25519 curve unavailable")
            EdDSAPublicKey(EdDSAPublicKeySpec(rawKey, curve))
        } catch (_: Exception) {
            throw CatalogueException.InvalidKey()
        }
        val signatureBytes = try {
            Base64.getDecoder().decode(envelope.signature)
        } catch (_: IllegalArgumentException) {
            throw CatalogueException.InvalidSignature()
        }
        val canonical = canonicalPayload(envelope.payload)
        val valid = try {
            EdDSAEngine(MessageDigest.getInstance(publicKey.params.hashAlgorithm)).run {
                initVerify(publicKey)
                update(canonical.toByteArray(Charsets.UTF_8))
                verify(signatureBytes)
            }
        } catch (_: Exception) {
            false
        }
        if (!valid) throw CatalogueException.InvalidSignature()

        val payload = envelope.payload
        if (payload.schema != 1 || payload.maxAgeSeconds !in 1..86400) {
            throw CatalogueException.InvalidPayload()
        }
        val generated = parseInstant(payload.generatedAt) ?: throw CatalogueException.InvalidPayload()
        val age = now().epochSecond - generated.epochSecond
        if (age > payload.maxAgeSeconds || age < -60) throw CatalogueException.Expired()

        payload.candidates.forEach { candidate ->
            if (candidate.id.isBlank() || candidate.host.isBlank() ||
                candidate.host.any { it.isWhitespace() || it == '/' || it == '@' } ||
                candidate.port !in 1..65535 || candidate.latencyMs < 0 ||
                (candidate.kind == "mtproto" && candidate.secret.isNullOrBlank()) ||
                candidate.kind !in setOf("mtproto", "socks5")) {
                throw CatalogueException.InvalidCandidate()
            }
        }
        return payload
    }

    private fun parseInstant(value: String): Instant? = try {
        Instant.parse(value)
    } catch (_: Exception) {
        try { java.time.OffsetDateTime.parse(value).toInstant() } catch (_: Exception) { null }
    }

    private fun canonicalPayload(payload: CataloguePayload): String {
        val json = Json { encodeDefaults = false; explicitNulls = false }
        val element = json.encodeToJsonElement(CataloguePayload.serializer(), payload)
        return canonicalize(element)
    }

    private fun canonicalize(element: JsonElement): String = when (element) {
        is JsonObject -> element.keys.sorted().joinToString(
            prefix = "{", postfix = "}", separator = ","
        ) { key ->
            JsonPrimitive(key).toString() + ":" + canonicalize(element.getValue(key))
        }
        is JsonArray -> element.joinToString(prefix = "[", postfix = "]", separator = ",") {
            canonicalize(it)
        }
        is JsonPrimitive -> element.toString()
        JsonNull -> "null"
    }
}
