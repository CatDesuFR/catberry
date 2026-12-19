package io.github.catdesufr.catberry.data

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

/** A GitHub release of CatDesuFR/catberry, with its downloads (name -> URL). */
@Serializable
data class Release(
    val tag: String,
    val name: String,
    val publishedAt: String,
    val url: String,
    val assets: Map<String, String>,
)

@Serializable
private data class GhAsset(val name: String, @SerialName("browser_download_url") val url: String)

@Serializable
private data class GhRelease(
    @SerialName("tag_name") val tag: String,
    val name: String? = null,
    @SerialName("published_at") val publishedAt: String? = null,
    @SerialName("html_url") val url: String = "",
    val assets: List<GhAsset> = emptyList(),
)

internal val json = Json { ignoreUnknownKeys = true; isLenient = true }

/** Parses GitHub's `GET /repos/{owner}/{repo}/releases` answer. */
fun parseReleases(text: String): List<Release> =
    json.decodeFromString<List<GhRelease>>(text).map { r ->
        Release(r.tag, r.name ?: r.tag, r.publishedAt ?: "", r.url, r.assets.associate { it.name to it.url })
    }

/** The highest `prefix-vX.Y.Z` release by version (not by date). */
fun newest(releases: List<Release>, prefix: String): Release? =
    releases.filter { it.tag.startsWith("$prefix-v") }
        .maxWithOrNull { a, b -> compareVersions(a.tag.removePrefix("$prefix-"), b.tag.removePrefix("$prefix-")) }

/** The version part of a `tool-vX.Y.Z` tag. */
fun versionOf(tag: String): String = tag.substringAfterLast("-v", tag)
