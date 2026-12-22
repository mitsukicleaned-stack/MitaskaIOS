package org.telegram.messenger.mitaska

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.telegram.messenger.MessagesController
import org.telegram.messenger.NotificationCenter
import org.telegram.messenger.SharedConfig
import org.telegram.tgnet.ConnectionsManager
import org.telegram.utils.proxy.ProxySettings
import com.mitaska.core.ProxyCandidate
import com.mitaska.core.TelegramProxyApplier

/**
 * Thin adapter for the Telegram-Android source tree (DrKLO/Telegram).
 * It delegates transport to Telegram's own native MTProto/SOCKS implementation.
 */
class TelegramAndroidProxyApplier : TelegramProxyApplier {
    suspend fun disable() = withContext(Dispatchers.Main.immediate) {
        MessagesController.getGlobalMainSettings().edit()
            .putBoolean("proxy_enabled", false)
            .apply()
        SharedConfig.currentProxy = null
        ConnectionsManager.setProxySettings(false, null)
        NotificationCenter.getGlobalInstance()
            .postNotificationName(NotificationCenter.proxySettingsChanged)
    }

    override suspend fun apply(candidate: ProxyCandidate) = withContext(Dispatchers.Main.immediate) {
        val type = when (candidate.kind) {
            "mtproto" -> ProxySettings.Type.MTPROTO
            "socks5" -> ProxySettings.Type.SOCKS5
            else -> error("Unsupported Telegram proxy type")
        }
        require(candidate.host.isNotBlank() && candidate.port in 1..65535)
        if (candidate.kind == "mtproto") require(!candidate.secret.isNullOrBlank())

        val settings = ProxySettings.builder()
            .setAddress(candidate.host)
            .setPort(candidate.port)
            .setUser(candidate.username.orEmpty())
            .setPassword(candidate.password.orEmpty())
            .setSecret(candidate.secret.orEmpty())
            .setType(type)
            .build()

        SharedConfig.loadProxyList()
        val proxyInfo = SharedConfig.addProxy(SharedConfig.ProxyInfo(settings))
        // Server-side latency is not a native device-side availability measurement.
        SharedConfig.currentProxy = proxyInfo

        MessagesController.getGlobalMainSettings().edit()
            .putString("proxy_ip", candidate.host)
            .putString("proxy_user", candidate.username.orEmpty())
            .putString("proxy_pass", candidate.password.orEmpty())
            .putString("proxy_secret", candidate.secret.orEmpty())
            .putInt("proxy_port", candidate.port)
            .putInt("proxy_type", ProxySettings.typeToInt(type))
            .putBoolean("proxy_enabled", true)
            .apply()

        ConnectionsManager.setProxySettings(true, settings)
        SharedConfig.saveProxyList()
        NotificationCenter.getGlobalInstance()
            .postNotificationName(NotificationCenter.proxySettingsChanged)
    }
}
