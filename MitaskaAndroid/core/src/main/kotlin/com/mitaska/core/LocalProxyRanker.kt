package com.mitaska.core

import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.withTimeoutOrNull

fun interface DeviceProxyProbe {
    /** A native Telegram probe; null means unavailable, not a guessed ping. */
    suspend fun ping(candidate: ProxyCandidate): Int?
}

/** Bound device traffic and rotate through candidates not yet tested on this refresh. */
class LocalProxyRanker(
    private val probe: DeviceProxyProbe,
    private val maxCandidates: Int = 12,
    private val parallelism: Int = 4,
    private val timeoutMillis: Long = 4_000L
) {
    private var offset = 0

    init {
        require(maxCandidates in 1..25 && parallelism in 1..4 && timeoutMillis in 100..10_000)
    }

    suspend fun measure(payload: CataloguePayload, activeId: String?): Map<String, Int?> {
        val ordered = payload.candidates.distinctBy { it.id }.sortedBy { it.latencyMs }
        if (ordered.isEmpty()) return emptyMap()
        val active = ordered.firstOrNull { it.id == activeId }
        val others = ordered.filterNot { it.id == activeId }
        val count = (maxCandidates - if (active == null) 0 else 1).coerceAtMost(others.size)
        val rotated = if (others.isEmpty()) emptyList() else List(count) { i ->
            others[(offset + i) % others.size]
        }
        if (others.isNotEmpty()) offset = (offset + count) % others.size
        val selected = listOfNotNull(active) + rotated
        val results = mutableMapOf<String, Int?>()
        for (batch in selected.chunked(parallelism)) {
            val measured = coroutineScope {
                batch.map { candidate ->
                    async {
                        val elapsed = try {
                            withTimeoutOrNull(timeoutMillis) {
                                probe.ping(candidate)?.takeIf { it in 0..120_000 }
                            }
                        } catch (e: CancellationException) {
                            throw e
                        } catch (_: Exception) {
                            null
                        }
                        candidate.id to elapsed
                    }
                }.awaitAll()
            }
            results.putAll(measured)
        }
        return results
    }
}
