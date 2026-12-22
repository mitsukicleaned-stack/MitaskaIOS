package com.mitaska.core

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.Json
import kotlinx.serialization.decodeFromString
import okhttp3.OkHttpClient
import okhttp3.Request
import java.util.concurrent.TimeUnit

class ProxyCatalogueRepository(
    private val endpoint: String,
    private val verifier: CatalogueVerifier,
    private val client: OkHttpClient = OkHttpClient.Builder()
        .connectTimeout(8, TimeUnit.SECONDS)
        .readTimeout(12, TimeUnit.SECONDS)
        .callTimeout(15, TimeUnit.SECONDS)
        .followRedirects(false)
        .followSslRedirects(false)
        .build()
) {
    private val json = Json { ignoreUnknownKeys = false }

    init {
        require(endpoint.startsWith("https://")) { "Catalogue endpoint must use HTTPS" }
    }

    suspend fun fetch(): CataloguePayload = withContext(Dispatchers.IO) {
        val request = Request.Builder()
            .url(endpoint)
            .header("Accept", "application/json")
            .header("Cache-Control", "no-cache")
            .get()
            .build()
        client.newCall(request).execute().use { response ->
            if (!response.isSuccessful) throw IllegalStateException("Catalogue HTTP ${response.code}")
            val responseBody = response.body ?: throw IllegalStateException("Empty catalogue response")
            val limit = 1_048_576L
            if (responseBody.contentLength() > limit) throw IllegalStateException("Catalogue too large")
            val source = responseBody.source()
            if (source.request(limit + 1)) throw IllegalStateException("Catalogue too large")
            val body = source.readUtf8()
            val envelope = json.decodeFromString<CatalogueEnvelope>(body)
            verifier.verify(envelope)
        }
    }
}
