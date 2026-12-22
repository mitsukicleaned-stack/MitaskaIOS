package org.telegram.messenger.mitaska

import android.os.Handler
import android.os.Looper
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.launch
import org.telegram.messenger.NotificationCenter
import org.telegram.messenger.UserConfig
import org.telegram.tgnet.ConnectionsManager
import com.mitaska.core.ProxyFailoverManager

/**
 * Watches Telegram's own connection state and requests a proxy failover only
 * after a bounded connection-to-proxy timeout. It does not switch on transient
 * network-loss notifications or while Telegram is already connected.
 */
class TelegramConnectionFailoverMonitor(
    private val manager: ProxyFailoverManager,
    private val scope: CoroutineScope,
    private val account: Int = UserConfig.selectedAccount,
    private val gracePeriodMs: Long = 12_000L,
    private val onNoHealthyProxy: () -> Unit = {}
) : NotificationCenter.NotificationCenterDelegate, AutoCloseable {

    private val handler = Handler(Looper.getMainLooper())
    private var closed = false
    private val failoverRunnable = Runnable {
        if (closed) return@Runnable
        val currentState = ConnectionsManager.getInstance(account).connectionState
        if (currentState == ConnectionsManager.ConnectionStateConnectingToProxy) {
            scope.launch {
                val next = manager.onActiveProxyFailed()
                if (next == null) onNoHealthyProxy()
            }
        }
    }

    fun start() {
        check(Looper.myLooper() == Looper.getMainLooper()) {
            "Monitor must be started on the main thread"
        }
        NotificationCenter.getInstance(account)
            .addObserver(this, NotificationCenter.didUpdateConnectionState)
        evaluateConnectionState()
    }

    override fun didReceivedNotification(id: Int, accountId: Int, vararg args: Any?) {
        if (closed || id != NotificationCenter.didUpdateConnectionState || accountId != account) return
        handler.post { evaluateConnectionState() }
    }

    private fun evaluateConnectionState() {
        if (closed) return
        val state = ConnectionsManager.getInstance(account).connectionState
        if (state == ConnectionsManager.ConnectionStateConnectingToProxy) {
            handler.removeCallbacks(failoverRunnable)
            handler.postDelayed(failoverRunnable, gracePeriodMs)
        } else {
            handler.removeCallbacks(failoverRunnable)
        }
    }

    override fun close() {
        closed = true
        handler.removeCallbacks(failoverRunnable)
        NotificationCenter.getInstance(account)
            .removeObserver(this, NotificationCenter.didUpdateConnectionState)
    }
}
