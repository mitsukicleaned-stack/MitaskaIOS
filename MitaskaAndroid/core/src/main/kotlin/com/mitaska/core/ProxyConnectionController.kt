package com.mitaska.core

import java.time.Instant
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock

enum class ConnectionMode { AUTOMATIC, MANUAL, DISABLED }

data class ConnectionStatus(
    val mode: ConnectionMode,
    val activeCandidateId: String? = null,
    val catalogueAvailable: Boolean = false,
    val refreshFailed: Boolean = false
)

/**
 * Application-owned, single-instance coordinator. All proxy mutations are serialized;
 * a network fetch does not hold the state lock, so opting out cannot be blocked by HTTP.
 *
 * loadCatalogue MUST verify the signed envelope before returning its payload.
 * Native connection events must carry the candidate ID captured when their timer started.
 * "active" means applied to the transport, not that Telegram is connected.
 */
class ProxyConnectionController(
    private val manager: ProxyFailoverManager,
    private val loadCatalogue: suspend () -> CataloguePayload,
    private val disableTransport: suspend () -> Unit,
    private val now: () -> Instant = { Instant.now() },
    initialMode: ConnectionMode = ConnectionMode.AUTOMATIC
) {
    private val stateLock = Mutex()
    private val refreshLock = Mutex()
    private var catalogue: CataloguePayload? = null
    private val mutableStatus = MutableStateFlow(ConnectionStatus(initialMode))
    val status: StateFlow<ConnectionStatus> = mutableStatus.asStateFlow()

    private fun usable(payload: CataloguePayload): Boolean {
        val age = now().epochSecond - Instant.parse(payload.generatedAt).epochSecond
        return age in -60L..payload.maxAgeSeconds.toLong()
    }

    private fun expireIfNeeded() {
        if (catalogue?.let(::usable) == false) {
            catalogue = null
            manager.clearCatalogue()
        }
    }

    private fun publish(mode: ConnectionMode = status.value.mode, failed: Boolean = status.value.refreshFailed) {
        mutableStatus.value = ConnectionStatus(
            mode, manager.state().activeCandidateId, catalogue != null, failed
        )
    }

    /** Refresh once at startup, then at a bounded cadence while the app is active. */
    suspend fun runRefreshLoop(intervalMillis: Long = 120_000L) {
        require(intervalMillis >= 30_000L)
        while (currentCoroutineContext().isActive) {
            refresh()
            delay(intervalMillis)
        }
    }

    suspend fun refresh() = refreshLock.withLock {
        if (status.value.mode == ConnectionMode.DISABLED) return@withLock
        val fresh = try {
            loadCatalogue()
        } catch (e: CancellationException) {
            throw e
        } catch (_: Exception) {
            null
        }
        stateLock.withLock state@{
            expireIfNeeded()
            if (status.value.mode == ConnectionMode.DISABLED) {
                publish()
                return@state
            }
            // A replayed or older response must not replace a newer verified catalogue.
            val previous = catalogue
            val accepted = fresh != null && usable(fresh) &&
                (previous == null || Instant.parse(fresh.generatedAt) >= Instant.parse(previous.generatedAt))
            if (accepted && fresh != null) {
                catalogue = fresh
                manager.updateCatalogue(fresh)
            }
            if (catalogue != null && status.value.mode == ConnectionMode.AUTOMATIC) {
                manager.considerFasterProxy()
            }
            publish(failed = !accepted)
        }
    }

    suspend fun selectManual(candidateId: String): Boolean = stateLock.withLock {
        expireIfNeeded()
        if (catalogue == null) {
            publish()
            return@withLock false
        }
        if (manager.selectManual(candidateId) == null) return@withLock false
        publish(mode = ConnectionMode.MANUAL)
        true
    }

    suspend fun enableAutomatic() {
        stateLock.withLock {
            expireIfNeeded()
            publish(mode = ConnectionMode.AUTOMATIC)
            if (catalogue != null) manager.considerFasterProxy()
            publish()
        }
        refresh()
    }

    suspend fun disable() = stateLock.withLock {
        disableTransport()
        manager.restoreActive(null)
        manager.clearCatalogue()
        catalogue = null
        publish(mode = ConnectionMode.DISABLED, failed = false)
    }

    suspend fun reportFailure(candidateId: String) {
        val needsRefresh = stateLock.withLock {
            expireIfNeeded()
            if (status.value.mode != ConnectionMode.AUTOMATIC ||
                manager.state().activeCandidateId != candidateId) {
                publish()
                return@withLock false
            }
            val next = manager.onActiveProxyFailed()
            publish()
            next == null
        }
        if (needsRefresh) refresh()
    }
}
