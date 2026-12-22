package com.mitaska.core

import kotlinx.coroutines.runBlocking
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

class ProxyFailoverManagerTest {
    private fun candidate(id: String, latency: Int) = ProxyCandidate(
        id = id, kind = "mtproto", host = "$id.example", port = 443,
        secret = "abcdef", sourceId = "test", latencyMs = latency,
        checkedAt = "2026-12-22T00:00:00Z"
    )

    @Test
    fun choosesLowestLatencyAndFailsOverImmediately() = runBlocking {
        val applied = mutableListOf<String>()
        val manager = ProxyFailoverManager(TelegramProxyApplier { applied += it.id })
        manager.updateCatalogue(CataloguePayload(
            schema = 1, generatedAt = "2026-12-22T00:00:00Z",
            maxAgeSeconds = 300,
            candidates = listOf(candidate("slow", 240), candidate("fast", 70))
        ))
        assertEquals("fast", manager.connectBest()?.id)
        assertEquals("slow", manager.onActiveProxyFailed()?.id)
        assertEquals(listOf("fast", "slow"), applied)
    }

    @Test
    fun doesNotSwitchForInsignificantLatencyImprovement() = runBlocking {
        val manager = ProxyFailoverManager(TelegramProxyApplier { })
        manager.updateCatalogue(CataloguePayload(
            1, "2026-12-22T00:00:00Z", 300,
            listOf(candidate("active", 100), candidate("slightly-faster", 50))
        ))
        manager.restoreActive("active")
        assertNull(manager.considerFasterProxy())
        assertEquals("active", manager.state().activeCandidateId)
    }

    @Test
    fun clearsActiveProxyWhenNoFallbackIsAvailable() = runBlocking {
        val manager = ProxyFailoverManager(TelegramProxyApplier { })
        manager.updateCatalogue(CataloguePayload(
            1, "2026-12-22T00:00:00Z", 300, listOf(candidate("only", 30))
        ))
        manager.connectBest()
        assertNull(manager.onActiveProxyFailed())
        assertNull(manager.state().activeCandidateId)
    }

    @Test
    fun failedCandidateIsTemporarilyExcluded() = runBlocking {
        var now = 1_000_000L
        val manager = ProxyFailoverManager(TelegramProxyApplier { }, nowMillis = { now })
        manager.updateCatalogue(CataloguePayload(
            1, "2026-12-22T00:00:00Z", 300,
            listOf(candidate("a", 20), candidate("b", 40))
        ))
        manager.connectBest()
        assertEquals("b", manager.onActiveProxyFailed()?.id)
        assertEquals("a", manager.onActiveProxyFailed()?.id)
        now += 5 * 60_000L
        assertEquals("a", manager.connectBest()?.id)
    }
}
