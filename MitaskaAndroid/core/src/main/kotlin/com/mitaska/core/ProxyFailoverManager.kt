package com.mitaska.core

import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.atomic.AtomicReference

/**
 * Adapter boundary to Telegram Android. The host app supplies an implementation
 * that applies a candidate through Telegram's ConnectionsManager and persists
 * it using Telegram's SharedConfig APIs.
 */
fun interface TelegramProxyApplier {
    suspend fun apply(candidate: ProxyCandidate)
}

data class ProxyState(
    val activeCandidateId: String? = null,
    val catalogueUpdatedAtEpochSeconds: Long? = null,
    val lastSwitchReason: String? = null
)

class ProxyFailoverManager(
    private val applier: TelegramProxyApplier,
    private val nowMillis: () -> Long = { System.currentTimeMillis() },
    private val failureCooldownMillis: Long = 5 * 60_000L,
    private val minimumSwitchImprovementMillis: Int = 80
) {
    private val candidates = AtomicReference<List<ProxyCandidate>>(emptyList())
    private val localScores = AtomicReference<Map<String, Int?>>(emptyMap())
    private val failedUntil = ConcurrentHashMap<String, Long>()
    private val state = AtomicReference(ProxyState())

    fun state(): ProxyState = state.get()

    fun updateCatalogue(payload: CataloguePayload) {
        localScores.set(emptyMap())
        candidates.set(payload.candidates.sortedWith(compareBy<ProxyCandidate> { it.latencyMs }.thenBy { it.id }))
        state.updateAndGet {
            it.copy(catalogueUpdatedAtEpochSeconds = nowMillis() / 1000)
        }
    }

    fun updateLocalScores(scores: Map<String, Int?>) {
        localScores.set(scores.toMap())
    }

    private fun score(candidate: ProxyCandidate): Int {
        val scores = localScores.get()
        if (scores.isEmpty()) return candidate.latencyMs
        return scores[candidate.id] ?: (120_001 + candidate.latencyMs)
    }

    private fun isLocallyUnavailable(candidate: ProxyCandidate): Boolean {
        val scores = localScores.get()
        return scores.containsKey(candidate.id) && scores[candidate.id] == null
    }

    /** Restores the proxy currently active in Telegram when the manager starts. */
    fun restoreActive(candidateId: String?) {
        state.updateAndGet { it.copy(activeCandidateId = candidateId, lastSwitchReason = "restored") }
    }

    /** Explicit user selection; never silently override it in the coordinator. */
    suspend fun selectManual(candidateId: String): ProxyCandidate? {
        val candidate = candidates.get().firstOrNull { it.id == candidateId } ?: return null
        applier.apply(candidate)
        state.updateAndGet { it.copy(activeCandidateId = candidate.id, lastSwitchReason = "manual-selection") }
        return candidate
    }

    fun clearCatalogue() {
        candidates.set(emptyList())
        localScores.set(emptyMap())
    }

    suspend fun connectBest(): ProxyCandidate? {
        val candidate = bestCandidate(excluding = null) ?: return null
        applier.apply(candidate)
        state.updateAndGet { it.copy(activeCandidateId = candidate.id, lastSwitchReason = "initial-selection") }
        return candidate
    }

    suspend fun onActiveProxyFailed(): ProxyCandidate? {
        val currentId = state.get().activeCandidateId
        if (currentId != null) failedUntil[currentId] = nowMillis() + failureCooldownMillis
        val next = bestCandidate(excluding = currentId) ?: run {
            state.updateAndGet { it.copy(activeCandidateId = null, lastSwitchReason = "no-healthy-proxy") }
            return null
        }
        applier.apply(next)
        state.updateAndGet { it.copy(activeCandidateId = next.id, lastSwitchReason = "connection-failure") }
        return next
    }

    suspend fun considerFasterProxy(): ProxyCandidate? {
        val currentId = state.get().activeCandidateId ?: return connectBest()
        val current = candidates.get().firstOrNull { it.id == currentId } ?: return connectBest()
        val faster = bestCandidate(excluding = currentId) ?: return null
        if (!isLocallyUnavailable(current) && score(current) - score(faster) < minimumSwitchImprovementMillis) return null
        applier.apply(faster)
        state.updateAndGet { it.copy(activeCandidateId = faster.id, lastSwitchReason = "faster-candidate") }
        return faster
    }

    private fun bestCandidate(excluding: String?): ProxyCandidate? {
        val now = nowMillis()
        failedUntil.entries.removeIf { it.value <= now }
        return candidates.get().asSequence()
            .filter { it.id != excluding && (failedUntil[it.id] ?: 0L) <= now && !isLocallyUnavailable(it) }
            .minWithOrNull(compareBy<ProxyCandidate> { score(it) }.thenBy { it.id })
    }
}
