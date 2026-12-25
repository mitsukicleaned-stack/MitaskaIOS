package org.telegram.messenger.mitaska

import android.app.Activity
import android.app.AlertDialog
import android.app.Application
import android.content.Context
import android.os.Bundle
import android.widget.Toast
import com.mitaska.core.CatalogueVerifier
import com.mitaska.core.ConnectionMode
import com.mitaska.core.LocalProxyRanker
import com.mitaska.core.ProxyCatalogueRepository
import com.mitaska.core.ProxyConnectionController
import com.mitaska.core.ProxyFailoverManager
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.launch
import org.telegram.messenger.ApplicationLoader
import org.telegram.messenger.UserConfig
import org.telegram.tgnet.ConnectionsManager

/** Foreground-only bridge. Empty compile configuration never contacts any server. */
object MitaskaRuntime : Application.ActivityLifecycleCallbacks {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private var pool: LabPool? = null
    private var installed = false
    private var started = 0
    private var refreshJob: Job? = null
    private var monitor: TelegramConnectionFailoverMonitor? = null
    private var account = -1
    private var app: Application? = null
    private var controller: ProxyConnectionController? = null
    private var repository: ProxyCatalogueRepository? = null
    private var ownsTransport = false

    private fun prefs() = requireNotNull(app).getSharedPreferences("mitaska_connect", Context.MODE_PRIVATE)

    @JvmStatic fun install(application: Application) {
        if (installed) return
        installed = true
        app = application
        if (!MitaskaBuildConfiguration.LAB_POOL && (MitaskaBuildConfiguration.ENDPOINT.isBlank() || MitaskaBuildConfiguration.PUBLIC_KEY.isBlank())) return
        val mode = runCatching {
            ConnectionMode.valueOf(prefs().getString("mode", ConnectionMode.AUTOMATIC.name)!!)
        }.getOrDefault(ConnectionMode.AUTOMATIC)
        ownsTransport = mode != ConnectionMode.DISABLED
        val applier = TelegramAndroidProxyApplier { ownsTransport }
        if (MitaskaBuildConfiguration.LAB_POOL) {
            val local = LabPool(application)
            pool = local
            controller = ProxyConnectionController(ProxyFailoverManager(applier), local::fetch, applier::disable, initialMode = mode)
            application.registerActivityLifecycleCallbacks(this)
            return
        }
        val repo = ProxyCatalogueRepository(
            MitaskaBuildConfiguration.ENDPOINT,
            CatalogueVerifier(MitaskaBuildConfiguration.PUBLIC_KEY),
            cache = AndroidSignedCatalogueCache(application)
        )
        repository = repo
        controller = ProxyConnectionController(
            ProxyFailoverManager(applier), repo::fetch, applier::disable,
            initialMode = mode, ranker = LocalProxyRanker(TelegramDeviceProxyProbe())
        )
        application.registerActivityLifecycleCallbacks(this)
    }

    private fun foreground() {
        val ctl = controller ?: return
        if (ctl.status.value.mode == ConnectionMode.DISABLED || !ownsTransport) return
        ApplicationLoader.postInitApplication()
        val selected = UserConfig.selectedAccount
        if (monitor == null || account != selected) {
            monitor?.close()
            account = selected
            monitor = TelegramConnectionFailoverMonitor(ctl, scope, selected).also { it.start() }
        }
        if (refreshJob?.isActive == true) return
        refreshJob = scope.launch {
            try {
                repository?.cached()?.let { ctl.bootstrap(it) }
                if (ctl.status.value.mode == ConnectionMode.MANUAL) {
                    ctl.refresh()
                    prefs().getString("manual_id", null)?.let { ctl.selectManual(it) }
                }
                if (pool == null) ctl.runRefreshLoop() else {
                    val local = requireNotNull(pool)
                    runCatching { MitaskaFeedJob.schedule(requireNotNull(app),true) }
                    launch {
                        while (true) {
                            local.collect()
                            kotlinx.coroutines.delay(if (local.sourceCount()==0) 300_000L else 900_000L)
                        }
                    }
                    while (true) {
                        ctl.refresh()
                        kotlinx.coroutines.delay(when { local.ready == 0 && local.testedCount < 60 -> 1200L; local.ready == 0 -> 6000L; local.ready < 3 -> 12000L; else -> 60000L })
                    }
                }
            } catch (e: CancellationException) {
                throw e
            } catch (_: Exception) {
                // Do not log proxy contents, account data, or secret-bearing errors.
            }
        }
    }

    @JvmStatic fun nativeOverride() {
        val ctl = controller ?: return
        ownsTransport = false
        if (pool != null) runCatching { MitaskaFeedJob.schedule(requireNotNull(app),false) }
        prefs().edit().putString("mode", ConnectionMode.DISABLED.name).apply()
        refreshJob?.cancel()
        refreshJob = null
        monitor?.close()
        monitor = null
        scope.launch { ctl.relinquish() }
    }

    @JvmStatic fun showSettings(activity: Activity?) {
        if (activity == null || activity.isFinishing) return
        val ctl = controller
        if (ctl == null) {
            AlertDialog.Builder(activity).setTitle("Mitaska Connect")
                .setMessage("Test build: live catalogue is not configured. No proxy will be changed.")
                .setPositiveButton(android.R.string.ok, null).show()
            return
        }
        fun diagnostics(): String {
        val state = ctl.status.value
        val connected = ConnectionsManager.getInstance(UserConfig.selectedAccount).connectionState ==
            ConnectionsManager.ConnectionStateConnected
        val message = pool?.let {
            "Режим " + state.mode.name + "\nВ базе " + it.total + " · Ответили " + it.ready + "\nПроверок " + it.testedCount + " · Источники за сутки " + it.sourceCount() + "/6" +
                "\nАктивный сервер " + (ctl.availableCandidates.value.firstOrNull { c -> c.id == state.activeCandidateId }?.host ?: "нет подтверждения")
        } ?: ("Mode: " + state.mode.name +
            "\nCatalogue: " + if (state.catalogueAvailable) "available" else "unavailable")
        return message + "\nTelegram " + if (connected) "подключён" else "подключение…"
        }
        val dialog = AlertDialog.Builder(activity).setTitle("Mitaska Connect")
            .setMessage(diagnostics())
            .setPositiveButton("Авто") { _, _ ->
                ownsTransport = true
                prefs().edit().putString("mode", ConnectionMode.AUTOMATIC.name).apply()
                scope.launch {
                    try { ctl.enableAutomatic(); foreground() }
                    catch (e: CancellationException) { throw e }
                    catch (_: Exception) { toast(activity, "Connection could not be applied") }
                }
            }
            .setNeutralButton("Серверы") { _, _ -> choose(activity, ctl) }
            .setNegativeButton("Выкл.") { _, _ ->
                ownsTransport = false
                if (pool != null) runCatching { MitaskaFeedJob.schedule(requireNotNull(app),false) }
                prefs().edit().putString("mode", ConnectionMode.DISABLED.name).apply()
                refreshJob?.cancel()
                refreshJob = null
                monitor?.close()
                monitor = null
                scope.launch { ctl.disable() }
            }.show()
        val updates = scope.launch {
            while (dialog.isShowing && !activity.isFinishing && !activity.isDestroyed) {
                dialog.setMessage(diagnostics())
                kotlinx.coroutines.delay(1000L)
            }
        }
        dialog.setOnDismissListener { updates.cancel() }
    }

    private fun choose(activity: Activity, ctl: ProxyConnectionController) {
        val candidates = ctl.availableCandidates.value
        if (candidates.isEmpty()) {
            toast(activity, "Пока нет доступных серверов")
            return
        }
        val labels = candidates.map { "${it.host}:${it.port} · ${it.latencyMs} ms" }.toTypedArray()
        AlertDialog.Builder(activity).setTitle("Выбор прокси")
            .setItems(labels) { _, index ->
                val candidate = candidates[index]
                ownsTransport = true
                scope.launch {
                    try {
                        if (ctl.selectManual(candidate.id)) {
                            prefs().edit().putString("mode", ConnectionMode.MANUAL.name)
                                .putString("manual_id", candidate.id).apply()
                            foreground()
                        } else toast(activity, "Catalogue expired")
                    } catch (e: CancellationException) { throw e }
                    catch (_: Exception) { toast(activity, "Proxy could not be applied") }
                }
            }.setNegativeButton(android.R.string.cancel, null).show()
    }

    private fun toast(activity: Activity, text: String) {
        Toast.makeText(activity, text, Toast.LENGTH_SHORT).show()
    }

    override fun onActivityStarted(activity: Activity) { started++; foreground() }
    override fun onActivityResumed(activity: Activity) { foreground() }
    override fun onActivityStopped(activity: Activity) {
        started = (started - 1).coerceAtLeast(0)
        if (started == 0) {
            refreshJob?.cancel()
            refreshJob = null
            monitor?.close()
            monitor = null
        }
    }
    override fun onActivityCreated(activity: Activity, state: Bundle?) {}
    override fun onActivityPaused(activity: Activity) {}
    override fun onActivitySaveInstanceState(activity: Activity, state: Bundle) {}
    override fun onActivityDestroyed(activity: Activity) {}
}
