package com.mitaska.core

import java.time.Instant
import kotlinx.serialization.json.Json
import kotlinx.serialization.decodeFromString
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith

class SignedCatalogueFixtureTest {
    private val fixture = Json.decodeFromString<CatalogueEnvelope>("""{"payload":{"schema":1,"generated_at":"2026-12-22T00:00:00Z","max_age_seconds":300,"candidates":[{"id":"alpha","kind":"mtproto","host":"alpha.example","port":443,"secret":"00112233445566778899aabbccddeeff","source_id":"test-fixture","latency_ms":20,"checked_at":"2026-12-22T00:00:00Z"},{"id":"beta","kind":"mtproto","host":"beta.example","port":443,"secret":"00112233445566778899aabbccddeeff","source_id":"test-fixture","latency_ms":80,"checked_at":"2026-12-22T00:00:00Z"},{"id":"gamma","kind":"mtproto","host":"gamma.example","port":443,"secret":"00112233445566778899aabbccddeeff","source_id":"test-fixture","latency_ms":140,"checked_at":"2026-12-22T00:00:00Z"}]},"algorithm":"Ed25519","key_id":"e1532ac0db3b517a","signature":"w/2Wzxa13pj4u//te8DadkZS05+EwQKj0JrpRvS5GxhO921AmsJw/YQTDNmUdfxkxpxMN7anWsrnxKbtFPVfBg=="}""")
    private val key = "Vu7JEqdDi50BA9JUiMj7+IxBykZ/dASjqNUBEnTg2FA="
    private val time = Instant.parse("2026-12-22T00:00:00Z")

    @Test
    fun verifiesPythonSignedCatalogue() {
        assertEquals(3, CatalogueVerifier(key) { time }.verify(fixture).candidates.size)
    }

    @Test
    fun rejectsTamperedCatalogue() {
        assertFailsWith<CatalogueException.InvalidSignature> {
            CatalogueVerifier(key) { time }.verify(fixture.copy(payload = fixture.payload.copy(maxAgeSeconds = 900)))
        }
    }

    @Test
    fun rejectsExpiredCatalogue() {
        assertFailsWith<CatalogueException.Expired> {
            CatalogueVerifier(key) { time.plusSeconds(301) }.verify(fixture)
        }
    }
}
