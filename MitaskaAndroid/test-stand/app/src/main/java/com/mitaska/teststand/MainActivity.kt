package com.mitaska.teststand

import android.app.Activity
import android.os.Bundle
import android.graphics.Color
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import com.mitaska.core.*
import java.time.Instant
import kotlinx.coroutines.*
import kotlinx.serialization.json.Json
import kotlinx.serialization.decodeFromString

/** No network permission and no account login. Exercises the same production core. */
class MainActivity : Activity() {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val fixtureTime = Instant.parse("2026-12-22T00:00:00Z")
    private var time = fixtureTime
    private var testResult = "Not yet checked"
    private val verifier = CatalogueVerifier("Vu7JEqdDi50BA9JUiMj7+IxBykZ/dASjqNUBEnTg2FA=") { time }
    private val envelope = Json.decodeFromString<CatalogueEnvelope>("""{"payload":{"schema":1,"generated_at":"2026-12-22T00:00:00Z","max_age_seconds":300,"candidates":[{"id":"alpha","kind":"mtproto","host":"alpha.example","port":443,"secret":"00112233445566778899aabbccddeeff","source_id":"test-fixture","latency_ms":20,"checked_at":"2026-12-22T00:00:00Z"},{"id":"beta","kind":"mtproto","host":"beta.example","port":443,"secret":"00112233445566778899aabbccddeeff","source_id":"test-fixture","latency_ms":80,"checked_at":"2026-12-22T00:00:00Z"},{"id":"gamma","kind":"mtproto","host":"gamma.example","port":443,"secret":"00112233445566778899aabbccddeeff","source_id":"test-fixture","latency_ms":140,"checked_at":"2026-12-22T00:00:00Z"}]},"algorithm":"Ed25519","key_id":"e1532ac0db3b517a","signature":"w/2Wzxa13pj4u//te8DadkZS05+EwQKj0JrpRvS5GxhO921AmsJw/YQTDNmUdfxkxpxMN7anWsrnxKbtFPVfBg=="}""")
    private lateinit var controller: ProxyConnectionController
    private lateinit var status: TextView
    private var simulatedNative: String? = null
    private val actions = mutableListOf<Button>()
    private var offline = false
    private val failed = mutableSetOf<String>()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val scroll = ScrollView(this)
        val layout = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            val p = (24 * resources.displayMetrics.density).toInt()
            setPadding(p, p, p, p)
        }
        scroll.addView(layout)
        setContentView(scroll)
        layout.addView(TextView(this).apply {
            text = "Mitaska Connect"
            textSize = 28f
        })
        layout.addView(TextView(this).apply {
            text = "Offline test stand · no Telegram account or real proxy traffic"
            textSize = 16f
        })
        status = TextView(this).apply {
            textSize = 18f
            setTextColor(Color.WHITE)
        }
        layout.addView(status)
        fun action(label: String, operation: suspend () -> Unit) {
            val button = Button(this).apply {
                text = label
                setOnClickListener {
                    scope.launch {
                        actions.forEach { it.isEnabled = false }
                        try { operation(); render() }
                        catch (e: CancellationException) { throw e }
                        catch (e: Exception) { status.text = "Test error: " + e.javaClass.simpleName }
                        finally { actions.forEach { it.isEnabled = true } }
                    }
                }
            }
            actions += button
            layout.addView(button)
        }
        reset()
        action("Run all offline checks") {
            reset()
            controller.refresh()
            check(controller.status.value.activeCandidateId == "beta")
            check(simulatedNative == "beta")
            failed += "beta"
            controller.reportFailure("beta")
            check(simulatedNative == "alpha")
            check(controller.selectManual("gamma"))
            check(simulatedNative == "gamma")
            offline = true
            controller.refresh()
            check(controller.status.value.mode == ConnectionMode.MANUAL)
            check(controller.status.value.refreshFailed && simulatedNative == "gamma")
            controller.disable()
            check(simulatedNative == null && controller.status.value.mode == ConnectionMode.DISABLED)
            check(runCatching { verifier.verify(envelope.copy(payload = envelope.payload.copy(maxAgeSeconds = 900))) }
                .exceptionOrNull() is CatalogueException.InvalidSignature)
            reset()
            controller.refresh()
            time = fixtureTime.plusSeconds(301)
            controller.refresh()
            check(!controller.status.value.catalogueAvailable && !controller.selectManual("gamma"))
            check(runCatching { verifier.verify(envelope) }.exceptionOrNull() is CatalogueException.Expired)
            testResult = "PASS — automatic, failover, manual, outage, disabled, signature and expiry"
        }
        action("Start automatic connection") { controller.enableAutomatic() }
        action("Simulate active proxy failure") {
            controller.status.value.activeCandidateId?.let { failed += it; controller.reportFailure(it) }
        }
        action("Choose Gamma manually") { controller.selectManual("gamma") }
        action("Turn off Mitaska") { controller.disable() }
        action("Toggle catalogue outage") { offline = !offline; controller.refresh() }
        action("Reject tampered catalogue") {
            val tampered = envelope.copy(payload = envelope.payload.copy(maxAgeSeconds = 900))
            check(runCatching { verifier.verify(tampered) }.exceptionOrNull() is CatalogueException.InvalidSignature)
            testResult = "PASS — tampered signature rejected"
        }
        action("Expire the signed catalogue") {
            time = fixtureTime.plusSeconds(301)
            controller.refresh()
            check(!controller.status.value.catalogueAvailable)
            check(!controller.selectManual("gamma"))
            check(runCatching { verifier.verify(envelope) }.exceptionOrNull() is CatalogueException.Expired)
            testResult = "PASS — expired catalogue rejected"
        }
        action("Reset the test") { reset(); controller.refresh() }
        scope.launch {
            actions.forEach { it.isEnabled = false }
            try { controller.refresh(); render() }
            catch (e: CancellationException) { throw e }
            catch (e: Exception) { status.text = "Test error: " + e.javaClass.simpleName }
            finally { actions.forEach { it.isEnabled = true } }
        }
    }

    private fun reset() {
        simulatedNative = null
        time = fixtureTime
        testResult = "Not yet checked"
        offline = false
        failed.clear()
        controller = ProxyConnectionController(
            ProxyFailoverManager(TelegramProxyApplier { simulatedNative = it.id }),
            { if (offline) error("Simulated catalogue outage") else verifier.verify(envelope) },
            { simulatedNative = null },
            { time },
            ranker = LocalProxyRanker(DeviceProxyProbe {
                if (it.id in failed) null else when (it.id) { "alpha" -> 90; "beta" -> 15; else -> 150 }
            })
        )
    }

    private fun render() {
        val s = controller.status.value
        status.text = "Mode: ${s.mode}\nApplied candidate: ${s.activeCandidateId ?: "none"}" +
            "\nSimulated transport: ${simulatedNative ?: "none"}" +
            "\nSigned catalogue: ${if (s.catalogueAvailable) "verified" else "unavailable"}" +
            "\nCatalogue network: ${if (offline) "simulated offline" else "simulated online"}" +
            "\nRefresh failed: ${s.refreshFailed}" +
            "\nValidation: $testResult"
    }

    override fun onDestroy() { scope.cancel(); super.onDestroy() }
}
