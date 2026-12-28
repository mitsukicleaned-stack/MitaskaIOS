package org.telegram.messenger.mitaska

import com.mitaska.core.DeviceProxyProbe
import com.mitaska.core.ProxyCandidate
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.telegram.messenger.UserConfig
import org.telegram.tgnet.ConnectionsManager

/** Native Telegram checkProxy performs the transport-level ping from this device. */
class TelegramDeviceProxyProbe : DeviceProxyProbe {
    override suspend fun ping(candidate: ProxyCandidate): Int? {
        val result = CompletableDeferred<Int?>()
        withContext(Dispatchers.Main.immediate) {
            val settings = candidate.toNativeSettings()
            if (!settings.isValid) {
                result.complete(null)
            } else {
                val request = ConnectionsManager.getInstance(UserConfig.selectedAccount)
                    .checkProxy(settings) { time ->
                        result.complete(time.takeIf { it in 0L..120_000L }?.toInt())
                    }
                if (request == 0L) result.complete(null)
            }
        }
        // LocalProxyRanker enforces the outer deadline; late native callbacks do not apply a proxy.
        return result.await()
    }
}
