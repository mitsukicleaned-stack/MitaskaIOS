package org.telegram.messenger.mitaska

import android.content.Context
import com.mitaska.core.CataloguePayload
import com.mitaska.core.ProxyCandidate
import kotlinx.coroutines.*
import org.json.JSONArray
import java.net.URL
import java.time.Instant
import javax.net.ssl.HttpsURLConnection

/** Isolated Lab mode. No public feed can replace a configured signed catalogue. */
internal class LabPool(private val context: Context) {
    private val prefs = context.getSharedPreferences("mitaska_lab_pool_v1", Context.MODE_PRIVATE)
    private val probe = TelegramDeviceProxyProbe()
    private val feeds = listOf(
        "https://raw.githubusercontent.com/tgmtproxy/telegram-mtproto-proxy-list/main/proxies.txt",
        "https://iwizard7.github.io/MTProxy_list/stable.txt",
        "https://raw.githubusercontent.com/shablin/mtproto-proxy/main/data/valid_proxy.txt",
        "https://raw.githubusercontent.com/kort0881/telegram-proxy-collector/main/verified/proxy_links_tme_clean.txt",
        "https://t.me/s/ProxyMTProto", "https://t.me/s/MTP_roto"
    )
    private val link = Regex("""(?:https://t\.me/|tg://)proxy\?server=([0-9.]{7,15})&port=(443|80|8443|8880|2053|2083|2087|2096)&secret=([a-f0-9]{32}|dd[a-f0-9]{32}|ee[a-f0-9]{32}(?:[a-f0-9]{2}){1,128})""")
    private data class Row(val line: String, val item: ProxyCandidate, var seen: Long,
        var tested: Long = 0, var failures: Int = 0, var ping: Int = -1)

    private fun parse(line: String, seen: Long): Row? {
        val (host, port, secret) = link.matchEntire(line)?.destructured ?: return null
        val parts = host.split('.')
        if (parts.size != 4 || parts.any { (it.toIntOrNull() ?: -1) !in 0..255 || it != it.toInt().toString() }) return null
        val (a,b,c) = parts.map { it.toInt() }
        if (a !in 1..223 || a in listOf(10,127) || a == 100 && b in 64..127 ||
            a == 169 && b == 254 || a == 172 && b in 16..31 ||
            a == 192 && (b in listOf(0,168) || b == 88 && c == 99) ||
            a == 198 && (b in 18..19 || b == 51 && c == 100) ||
            a == 203 && b == 0 && c == 113) return null
        val id = host + "-" + port + "-" + java.util.UUID.nameUUIDFromBytes(secret.toByteArray())
        return Row(line, ProxyCandidate(id, "mtproto", host, port.toInt(), secret,
            sourceId = "lab", latencyMs = 0, checkedAt = Instant.EPOCH.toString()), seen)
    }

    private fun download(url: String): List<String> {
        val conn = URL(url).openConnection() as HttpsURLConnection
        try {
            conn.instanceFollowRedirects = false
            conn.connectTimeout = 4000
            conn.readTimeout = 4000
            if (conn.responseCode != 200) return emptyList()
            val bytes = ByteArray(512 * 1024)
            val deadline = android.os.SystemClock.elapsedRealtime() + 8000
            conn.inputStream.use { input ->
                var n = 0
                while (n < bytes.size && android.os.SystemClock.elapsedRealtime() < deadline) {
                    val count = input.read(bytes,n,bytes.size-n)
                    if (count < 0) return extract(String(bytes,0,n,Charsets.UTF_8))
                    n += count
                }
            }
            return emptyList()
        } finally { conn.disconnect() }
    }

    private val rawLink = Regex("""(?:https://t\.me/|tg://)proxy\?server=([0-9.]{7,15})&port=([0-9]{1,5})&secret=([a-zA-Z0-9_%+/=-]{20,500})(?=[\s"'<>#&]|$)""")
    private fun extract(body: String): List<String> {
        val hex = Regex("[0-9A-Fa-f]+")
        return rawLink.findAll(body.replace("&amp;","&")).take(2500).mapNotNull { m ->
            val (host,port,raw) = m.destructured
            val v = android.net.Uri.decode(raw)
            val key = if (hex.matches(v)) v.lowercase() else try {
                android.util.Base64.decode(v.replace('-','+').replace('_','/'),0)
                    .joinToString("") { (it.toInt() and 255).toString(16).padStart(2,'0') }
            } catch (_: IllegalArgumentException) { return@mapNotNull null }
            parse("https://t.me/proxy?server=$host&port=$port&secret=$key",0L)?.line
        }.distinctBy { it.substringBefore("&port=") }.take(500).toList()
    }
    suspend fun collect() = withContext(Dispatchers.IO) {
        val results = feeds.map { url -> async {
            try { download(url) } catch (e: CancellationException) { throw e }
            catch (_: Exception) { emptyList<String>() }
        } }.awaitAll()
        currentCoroutineContext().ensureActive()
        val editor = prefs.edit()
        val stamp = Instant.now().epochSecond
        results.forEachIndexed { index, lines ->
            if (lines.isNotEmpty()) editor.putString("feed$index",lines.joinToString("\n")).putLong("time$index",stamp)
        }
        editor.putLong("attempt",stamp).apply()
    }
    fun sourceCount(): Int = feeds.indices.count { Instant.now().epochSecond - prefs.getLong("time$it",0L) in 0L..86400L }
    @Volatile var testedCount = 0
    @Volatile var total = 0
    @Volatile var ready = 0
    private var cold = true

    suspend fun fetch(): CataloguePayload = withContext(Dispatchers.IO) {
        val now = Instant.now().epochSecond
        val rows = linkedMapOf<String,Row>()
        val saved = try { JSONArray(prefs.getString("rows","[]") ?: "[]") }
            catch (_: org.json.JSONException) { JSONArray() }
        for (i in 0 until saved.length()) {
            val v = saved.getJSONArray(i)
            val r = parse(v.getString(0),v.getLong(1)) ?: continue
            r.tested = v.getLong(2)
            r.failures = v.getInt(3)
            r.ping = v.getInt(4)
            if (now - r.seen in 0L..86400L || r.failures >= 3 && now-r.tested in 0L..21600L)
                rows[r.item.host] = r
        }
        fun ingest(lines: List<String>, stamp: Long): Boolean {
            var valid = false
            for (line in lines) {
                val r = parse(line.trim(),stamp) ?: continue
                valid = true
                val old = rows[r.item.host]
                if (old == null && rows.size >= 1000) {
                    val stale = rows.values.firstOrNull { it.seen < stamp && it.ping < 0 && it.failures < 3 }
                    if (stale != null) rows.remove(stale.item.host)
                }
                if (old == null && rows.size < 1000) rows[r.item.host] = r
                else if (old != null && old.item.id == r.item.id) old.seen = maxOf(old.seen,stamp)
                else if (old != null && old.failures >= 3 && now-old.tested >= 21600) rows[r.item.host] = r
            }
            return valid
        }
        if (rows.isEmpty()) {
            val stamp = Instant.parse("2026-12-24T00:00:00Z").epochSecond
            if (now-stamp in -3600L..604800L) {
                val lines = context.assets.open("mitaska_seed.txt").bufferedReader().use { it.readLines() }
                ingest(lines.take(3) + lines.drop(3).shuffled(),now)
            }
        }
        for (i in feeds.indices) {
            val t = prefs.getLong("time$i",0L)
            if (now-t in 0L..86400L) ingest(prefs.getString("feed$i","").orEmpty().lines(),t)
        }
        suspend fun checkBatch(batch: List<Row>) = coroutineScope {
            batch.map { row -> async {
                val ms = try { withTimeoutOrNull(4000L) { probe.ping(row.item) } }
                    catch (e: CancellationException) { throw e }
                    catch (_: Exception) { null }
                row.tested = Instant.now().epochSecond
                if (ms != null) row.seen = row.tested
                row.ping = ms ?: -1
                row.failures = if (ms == null) row.failures + 1 else 0
            } }.awaitAll()
        }
        fun available() = rows.values.filter { it.ping >= 0 && now-it.tested in -60L..300L }
        fun eligible() = rows.values.filter { it.tested == 0L || now-it.tested >=
            when (it.failures) { 0 -> 120L; 1 -> 300L; 2 -> 1800L; else -> 21600L } }
            .shuffled().sortedBy { if (it.tested == 0L) now - 600L else it.tested }
        val recheck = rows.values.filter { it.ping >= 0 && (cold || now-it.tested >= 120) }.sortedBy { it.ping }.take(2)
        total = rows.size
        val initial = if (saved.length()==0) rows.values.take(2) else emptyList()
        val first = (recheck + initial + eligible()).distinctBy { it.item.host }.take(4)
        checkBatch(first)
        cold = false
        testedCount += first.size
        val data = JSONArray()
        for (r in rows.values) data.put(JSONArray().put(r.line).put(r.seen).put(r.tested).put(r.failures).put(r.ping))
        prefs.edit().putString("rows",data.toString()).apply()
        total = rows.values.count { it.failures < 3 }
        val live = available().sortedBy { it.ping }.map {
            it.item.copy(latencyMs = it.ping, checkedAt = Instant.ofEpochSecond(it.tested).toString())
        }
        ready = live.size
        CataloguePayload(1,Instant.now().toString(),90,live)
    }
}

class MitaskaFeedJob : android.app.job.JobService() {
    private var work: Job? = null
    override fun onStartJob(params: android.app.job.JobParameters): Boolean {
        if (getSharedPreferences("mitaska_connect",0).getString("mode","") == "DISABLED") return false
        work = CoroutineScope(Dispatchers.Main).launch {
            try { LabPool(applicationContext).collect() }
            finally { if (isActive) jobFinished(params,false) }
        }
        return true
    }
    override fun onStopJob(params: android.app.job.JobParameters): Boolean {
        work?.cancel()
        return false
    }
    companion object {
        fun schedule(ctx: Context, enabled: Boolean) {
            val scheduler = ctx.getSystemService(android.app.job.JobScheduler::class.java) ?: return
            val id = 740304
            if (!enabled) scheduler.cancel(id)
            else if (scheduler.getPendingJob(id) == null)
                scheduler.schedule(android.app.job.JobInfo.Builder(id,android.content.ComponentName(ctx,MitaskaFeedJob::class.java))
                    .setPeriodic(3600000L).setRequiredNetworkType(android.app.job.JobInfo.NETWORK_TYPE_UNMETERED)
                    .setRequiresBatteryNotLow(true).build())
        }
    }
}
