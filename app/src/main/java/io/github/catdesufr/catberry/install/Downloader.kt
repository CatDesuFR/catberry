package io.github.catdesufr.catberry.install

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import okhttp3.OkHttpClient
import okhttp3.Request
import java.io.IOException
import java.util.concurrent.TimeUnit

object Downloader {
    val client: OkHttpClient = OkHttpClient.Builder()
        .connectTimeout(15, TimeUnit.SECONDS)
        .readTimeout(60, TimeUnit.SECONDS)
        .build()

    suspend fun bytes(url: String): ByteArray = withContext(Dispatchers.IO) {
        client.newCall(
            Request.Builder().url(url).header("User-Agent", "catberry-android").header("Accept", "application/vnd.github+json, */*").build(),
        ).execute().use { r ->
            if (!r.isSuccessful) throw IOException("HTTP ${r.code}")
            r.body?.bytes() ?: throw IOException("empty answer")
        }
    }

    suspend fun text(url: String): String = bytes(url).decodeToString()
}
