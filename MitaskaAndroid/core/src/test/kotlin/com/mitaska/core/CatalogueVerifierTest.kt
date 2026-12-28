package com.mitaska.core

import kotlin.test.Test
import kotlin.test.assertFailsWith

class CatalogueVerifierTest {
    @Test
    fun rejectsWrongAlgorithmBeforeParsingSignature() {
        val verifier = CatalogueVerifier("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=")
        val envelope = CatalogueEnvelope(
            payload = CataloguePayload(1, "2026-12-22T00:00:00Z", 300, emptyList()),
            signature = "not-base64",
            keyId = "0000000000000000",
            algorithm = "RSA"
        )
        assertFailsWith<CatalogueException.UnsupportedAlgorithm> { verifier.verify(envelope) }
    }

    @Test
    fun rejectsMalformedPinnedKey() {
        val verifier = CatalogueVerifier("not-base64")
        val envelope = CatalogueEnvelope(
            payload = CataloguePayload(1, "2026-12-22T00:00:00Z", 300, emptyList()),
            signature = "AA==",
            keyId = "0000000000000000",
            algorithm = "Ed25519"
        )
        assertFailsWith<CatalogueException.InvalidKey> { verifier.verify(envelope) }
    }
}
