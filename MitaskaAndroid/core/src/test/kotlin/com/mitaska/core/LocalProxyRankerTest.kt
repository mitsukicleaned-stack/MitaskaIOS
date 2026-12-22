package com.mitaska.core

import java.time.Instant
import kotlinx.coroutines.runBlocking
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class LocalProxyRankerTest {
    private val now = Instant.parse("2026-12-22T00:00:00Z")
    private fun candidate(id: String, serverLatency: Int) = ProxyCandidate(
        id, "mtproto", "$id.example", 443, secret = "00112233445566778899aabbccddeeff",
        sourceId = "test", latencyMs = serverLatency, checkedAt = now.toString()
    )
    private fun payload(vararg candidates: ProxyCandidate) =
        CataloguePayload(1, now.toString(), 300, candidates.toList())

    @Test
    fun measuredDeviceLatencyBeatsServerLatency() = runBlocking {
        val applied = mutableListOf<String>()
        val manager = ProxyFailoverManager(TelegramProxyApplier { applied += it.id })
        val ranker = LocalProxyRanker(DeviceProxyProbe { if (it.id == "b") 15 else 600 })
        val controller = ProxyConnectionController(manager, { payload(candidate("a", 10), candidate("b", 200)) },
            {}, { now }, ranker = ranker)
        controller.refresh()
        assertEquals(listOf("b"), applied)
    }

    @Test
    fun unreachableCandidateExcludedButManualStillAvailable() = runBlocking {
        val applied = mutableListOf<String>()
        val manager = ProxyFailoverManager(TelegramProxyApplier { applied += it.id })
        val controller = ProxyConnectionController(manager, { payload(candidate("a", 10), candidate("b", 200)) },
            {}, { now }, ranker = LocalProxyRanker(DeviceProxyProbe { if (it.id == "a") null else 50 }))
        controller.refresh()
        assertEquals(listOf("b"), applied)
        assertTrue(controller.selectManual("a"))
        assertEquals(listOf("b", "a"), applied)
    }

    @Test
    fun rotatesBoundedProbesAndAlwaysChecksActive() = runBlocking {
        val data = payload(*List(8) { candidate(it.toString(), it) }.toTypedArray())
        val ranker = LocalProxyRanker(DeviceProxyProbe { 10 }, maxCandidates = 3)
        val first = ranker.measure(data, "7").keys
        val second = ranker.measure(data, "7").keys
        assertEquals(3, first.size)
        assertEquals(3, second.size)
        assertTrue("7" in first && "7" in second)
        assertEquals(5, (first + second).size)
    }
}
