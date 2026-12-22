package com.mitaska.core

import java.time.Instant
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class ProxyConnectionControllerTest {
    private val start = Instant.parse("2026-12-22T00:00:00Z")
    private fun candidate(id: String, latency: Int) = ProxyCandidate(
        id, "mtproto", "$id.example", 443, secret = "00112233445566778899aabbccddeeff",
        sourceId = "test", latencyMs = latency, checkedAt = start.toString()
    )
    private fun payload(instant: Instant = start, candidates: List<ProxyCandidate> =
        listOf(candidate("a", 20), candidate("b", 150))) =
        CataloguePayload(1, instant.toString(), 300, candidates)

    @Test
    fun startupFailoverAndIgnoreStaleNotification() = runBlocking {
        val applied = mutableListOf<String>()
        val manager = ProxyFailoverManager(TelegramProxyApplier { applied += it.id })
        val controller = ProxyConnectionController(manager, { payload() }, {}, { start })
        controller.refresh()
        assertEquals("a", controller.status.value.activeCandidateId)
        controller.reportFailure("a")
        controller.reportFailure("a")
        assertEquals("b", controller.status.value.activeCandidateId)
        assertEquals(listOf("a", "b"), applied)
    }

    @Test
    fun manualSelectionSurvivesRefreshAndFailure() = runBlocking {
        val applied = mutableListOf<String>()
        val controller = ProxyConnectionController(
            ProxyFailoverManager(TelegramProxyApplier { applied += it.id }),
            { payload() }, {}, { start }
        )
        controller.refresh()
        assertTrue(controller.selectManual("b"))
        controller.refresh()
        controller.reportFailure("b")
        assertEquals(ConnectionMode.MANUAL, controller.status.value.mode)
        assertEquals(listOf("a", "b"), applied)
        controller.enableAutomatic()
        assertEquals("a", controller.status.value.activeCandidateId)
    }

    @Test
    fun expiredCatalogueIsNotUsedForNewConnection() = runBlocking {
        var now = start
        var reachable = true
        val applied = mutableListOf<String>()
        val controller = ProxyConnectionController(
            ProxyFailoverManager(TelegramProxyApplier { applied += it.id }),
            { if (reachable) payload() else error("offline") }, {}, { now }
        )
        controller.refresh()
        reachable = false
        now = start.plusSeconds(301)
        controller.refresh()
        assertFalse(controller.status.value.catalogueAvailable)
        assertFalse(controller.selectManual("b"))
        controller.reportFailure("a")
        assertEquals(listOf("a"), applied)
    }

    @Test
    fun optOutDuringFetchDoesNotApplyLateResult() = runBlocking {
        val fetchStarted = CompletableDeferred<Unit>()
        val result = CompletableDeferred<CataloguePayload>()
        val applied = mutableListOf<String>()
        var disabled = false
        val controller = ProxyConnectionController(
            ProxyFailoverManager(TelegramProxyApplier { applied += it.id }),
            { fetchStarted.complete(Unit); result.await() },
            { disabled = true }, { start }
        )
        val refresh = launch { controller.refresh() }
        fetchStarted.await()
        controller.disable()
        result.complete(payload())
        refresh.join()
        assertTrue(disabled)
        assertTrue(applied.isEmpty())
        assertEquals(ConnectionMode.DISABLED, controller.status.value.mode)
    }

    @Test
    fun temporaryRefreshFailureKeepsUnexpiredFallback() = runBlocking {
        var reachable = true
        val applied = mutableListOf<String>()
        val controller = ProxyConnectionController(
            ProxyFailoverManager(TelegramProxyApplier { applied += it.id }),
            { if (reachable) payload() else error("offline") }, {}, { start }
        )
        controller.refresh()
        reachable = false
        controller.refresh()
        controller.reportFailure("a")
        assertEquals(listOf("a", "b"), applied)
        assertTrue(controller.status.value.refreshFailed)
    }
}
