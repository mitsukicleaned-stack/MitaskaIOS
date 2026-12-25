package org.telegram.messenger.mitaska

import android.os.Handler
import android.os.Looper
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.launch
import kotlinx.coroutines.flow.collect
import org.telegram.messenger.NotificationCenter
import org.telegram.messenger.UserConfig
import org.telegram.tgnet.ConnectionsManager
import com.mitaska.core.ProxyConnectionController

/** Observe native transport; repeated state notifications do not postpone a scheduled timeout. */
class TelegramConnectionFailoverMonitor(
    private val controller: ProxyConnectionController,
    private val scope: CoroutineScope,
    private val account: Int = UserConfig.selectedAccount,
    private val gracePeriodMs: Long = 12_000L
) : NotificationCenter.NotificationCenterDelegate, AutoCloseable {
    private val handler = Handler(Looper.getMainLooper())
    private var started = false
    private var pending: Runnable? = null
    private var pendingId: String? = null
    private var failover: Job? = null
    private var statusObserver: Job? = null

    fun start() {
        check(Looper.myLooper() == Looper.getMainLooper())
        if (started) return
        started = true
        NotificationCenter.getInstance(account)
            .addObserver(this, NotificationCenter.didUpdateConnectionState)
        statusObserver = scope.launch { controller.status.collect { evaluateConnectionState() } }
        evaluateConnectionState()
    }

    override fun didReceivedNotification(id: Int, accountId: Int, vararg args: Any?) {
        if (id != NotificationCenter.didUpdateConnectionState || accountId != account) return
        handler.post { evaluateConnectionState() }
    }

    private fun cancelTimer() {
        pending?.let { handler.removeCallbacks(it) }
        pending = null
        pendingId = null
    }

    private fun evaluateConnectionState() {
        if (!started) return
        val id = controller.status.value.activeCandidateId
        val connecting = ConnectionsManager.getInstance(account).connectionState ==
            ConnectionsManager.ConnectionStateConnectingToProxy
        if (!connecting || id == null) {
            cancelTimer()
            return
        }
        if (pendingId == id || failover?.isActive == true) return
        cancelTimer()
        pendingId = id
        pending = Runnable {
            cancelTimer()
            if (!started || ConnectionsManager.getInstance(account).connectionState !=
                ConnectionsManager.ConnectionStateConnectingToProxy) return@Runnable
            failover = scope.launch {
                try {
                    controller.reportFailure(id)
                } finally {
                    handler.post { evaluateConnectionState() }
                }
            }
        }.also { handler.postDelayed(it, gracePeriodMs) }
    }

    override fun close() {
        check(Looper.myLooper() == Looper.getMainLooper())
        if (!started) return
        started = false
        cancelTimer()
        failover?.cancel()
        statusObserver?.cancel()
        statusObserver = null
        NotificationCenter.getInstance(account)
            .removeObserver(this, NotificationCenter.didUpdateConnectionState)
    }
}
