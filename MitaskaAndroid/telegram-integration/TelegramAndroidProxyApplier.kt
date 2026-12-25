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
class TelegramAndroidProxyApplier(private val canApply: () -> Boolean = { true }) : TelegramProxyApplier {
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
        check(canApply()) { "Mitaska does not own the native proxy settings" }
        val settings = candidate.toNativeSettings()
        SharedConfig.proxyRotationEnabled = false
        SharedConfig.saveConfig()

        SharedConfig.loadProxyList()
        val proxyInfo = SharedConfig.addProxy(SharedConfig.ProxyInfo(settings))
        // Server-side latency is not a native device-side availability measurement.
        SharedConfig.currentProxy = proxyInfo

        val editor = MessagesController.getGlobalMainSettings().edit()
        settings.toSharedPreferences(editor)
        editor.putBoolean("proxy_enabled", true).apply()

        ConnectionsManager.setProxySettings(true, settings)
        SharedConfig.saveProxyList()
        NotificationCenter.getGlobalInstance()
            .postNotificationName(NotificationCenter.proxySettingsChanged)
    }
}

internal fun ProxyCandidate.toNativeSettings(): ProxySettings {
    val type = when (kind) {
        "mtproto" -> ProxySettings.Type.MTPROTO
        "socks5" -> ProxySettings.Type.SOCKS5
        else -> error("Unsupported Telegram proxy type")
    }
    require(host.isNotBlank() && port in 1..65535)
    if (kind == "mtproto") require(!secret.isNullOrBlank())
    return ProxySettings.builder()
        .setAddress(host)
        .setPort(port)
        .setUser(username.orEmpty())
        .setPassword(password.orEmpty())
        .setSecret(secret.orEmpty())
        .setType(type)
        .build()
}
