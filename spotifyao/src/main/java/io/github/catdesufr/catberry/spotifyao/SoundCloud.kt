package io.github.catdesufr.catberry.spotifyao

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.contentOrNull
import java.io.ByteArrayOutputStream
import java.net.URI

// The SoundCloud side of spotifyao on the phone: which links are tracks, and
// reading what SoundCloud's own web player reads (the same steps yt-dlp takes
// on PC). The downloading itself is in install/SongSaver.kt.

sealed interface LinkCheck {
    data class Ok(val url: String) : LinkCheck
    data class Set(val url: String) : LinkCheck  // a playlist: every song in it is saved
    data object NotTrack : LinkCheck  // a profile, likes, search...
    data object Invalid : LinkCheck
}

/** The same rules as spotifyao on PC (addon/lib/soundcloud.js). */
fun checkSoundCloudLink(text: String): LinkCheck {
    val s = text.trim()
    if (s.isEmpty()) return LinkCheck.Invalid
    val uri = runCatching { URI(if (Regex("^https?://", RegexOption.IGNORE_CASE).containsMatchIn(s)) s else "https://$s") }
        .getOrNull() ?: return LinkCheck.Invalid
    val host = uri.host?.lowercase() ?: return LinkCheck.Invalid
    val parts = (uri.path ?: "").split('/').filter { it.isNotEmpty() }
    if (host == "on.soundcloud.com") return if (parts.size == 1) LinkCheck.Ok("https://on.soundcloud.com/${parts[0]}") else LinkCheck.Invalid
    if (host != "soundcloud.com" && host != "www.soundcloud.com" && host != "m.soundcloud.com") return LinkCheck.Invalid
    // A private link ends in its secret ("s-..."), which SoundCloud needs to find it.
    fun secret(i: Int) = parts.getOrNull(i)?.takeIf { it.startsWith("s-") }
    if (parts.getOrNull(1) == "sets" && parts.size >= 3) {
        val token = secret(3)
        if (parts.size > 3 && token == null) return LinkCheck.NotTrack
        return LinkCheck.Set("https://soundcloud.com/${parts[0]}/sets/${parts[2]}" + (token?.let { "/$it" } ?: ""))
    }
    val notTracks = setOf("likes", "tracks", "albums", "sets", "reposts", "followers", "following", "popular-tracks", "comments")
    val token = secret(2)
    if (parts.size !in 2..3 || (parts.size == 3 && token == null) || parts[1] in notTracks ||
        parts[0] in setOf("discover", "search", "you", "stream", "charts")) return LinkCheck.NotTrack
    return LinkCheck.Ok("https://soundcloud.com/${parts[0]}/${parts[1]}" + (token?.let { "/$it" } ?: ""))
}

/** The first link in what another app shared ("Listen to … on #SoundCloud\nhttps://…"). */
fun linkInSharedText(text: String): String? = Regex("""https?://\S+""").find(text)?.value

/** SoundCloud's public web-player key, as it appears in its scripts. */
fun findClientId(js: String): String? =
    Regex("""client_id["']?\s*[:=]\s*["']?([A-Za-z0-9]{32})(?![A-Za-z0-9])""").find(js)?.groupValues?.get(1)

/** The web player's scripts on soundcloud.com (the key is in one of them, usually a late one). */
fun assetScripts(html: String): List<String> =
    Regex("""<script[^>]+src="(https://a-v2\.sndcdn\.com/assets/[^"]+\.js)"""").findAll(html).map { it.groupValues[1] }.toList()

enum class StreamKind {
    Mp3File,  // one MP3: saved as is
    Mp3Hls,   // MP3 in pieces: joined
    AacHls,   // AAC in pieces (most tracks now): converted to MP3 on the phone
}

data class Stream(val url: String, val kind: StreamKind)

data class TrackInfo(
    val title: String,
    val artist: String,
    val artwork: String?,
    val authorization: String?,
    val stream: Stream?,  // null: nothing the phone can save (Opus only)
    val previewOnly: Boolean = false,  // Go+: only a 30-second preview is handed out
    val id: Long = 0,
    val officialDownload: Boolean = false,  // the artist allows downloading their file
    val secretToken: String? = null,  // a private song: needed to fetch it
    val encrypted: Boolean = false,  // only handed out encrypted (for SoundCloud's own player)
)

/** The song ids of a set (playlist) from api-v2 /resolve: whole songs and id-only ones alike. */
fun playlistTrackIds(json: JsonObject): List<Long> =
    (json["tracks"] as? JsonArray).orEmpty().mapNotNull { (it as? JsonObject)?.str("id")?.toLongOrNull() }

fun playlistTitle(json: JsonObject): String = json.str("title") ?: "playlist"

private fun JsonObject.str(key: String): String? = (this[key] as? JsonPrimitive)?.contentOrNull
private fun JsonObject.obj(key: String): JsonObject? = this[key] as? JsonObject

/** api-v2 /resolve's answer for a track. */
fun parseTrack(json: JsonObject): TrackInfo? {
    val title = json.str("title") ?: return null
    val user = json.obj("user")
    val artist = json.obj("publisher_metadata")?.str("artist")?.takeIf { it.isNotBlank() } ?: user?.str("username") ?: ""
    val art = (json.str("artwork_url") ?: user?.str("avatar_url"))?.replace("-large.", "-t500x500.")
    val transcodings = (json.obj("media")?.get("transcodings") as? JsonArray).orEmpty().mapNotNull { it as? JsonObject }
    fun find(protocol: String, mime: String) = transcodings.firstOrNull {
        val f = it.obj("format")
        val m = f?.str("mime_type") ?: ""
        // "audio/mpegurl" is the adaptive one, which answers with nothing.
        f?.str("protocol") == protocol && (m == mime || m.startsWith("$mime;"))
    }?.str("url")
    val stream = find("progressive", "audio/mpeg")?.let { Stream(it, StreamKind.Mp3File) }
        ?: find("hls", "audio/mpeg")?.let { Stream(it, StreamKind.Mp3Hls) }
        ?: find("hls", "audio/mp4")?.let { Stream(it, StreamKind.AacHls) }
    return TrackInfo(
        title, artist, art, json.str("track_authorization"), stream,
        previewOnly = json.str("policy") == "SNIP",
        id = json.str("id")?.toLongOrNull() ?: 0,
        officialDownload = json.str("downloadable") == "true" && json.str("has_downloads_left") != "false",
        secretToken = json.str("secret_token"),
        encrypted = stream == null && transcodings.any { it.obj("format")?.str("protocol")?.contains("encrypted") == true },
    )
}

/**
 * The pieces of an HLS playlist in order: the init piece (EXT-X-MAP) first if
 * there is one, relative URLs resolved against the playlist's own URL.
 */
fun hlsSegments(m3u8: String, playlistUrl: String): List<String> {
    val base = URI(playlistUrl)
    val lines = m3u8.lines().map { it.trim() }
    val init = lines.firstOrNull { it.startsWith("#EXT-X-MAP:") }
        ?.let { Regex("""URI="([^"]+)"""").find(it)?.groupValues?.get(1) }
    val pieces = lines.filter { it.isNotEmpty() && !it.startsWith("#") }
    return (listOfNotNull(init) + pieces).map { base.resolve(it).toString() }
}

/** "Artist - Title.mp3", without characters file systems refuse. */
fun songFileName(artist: String, title: String): String {
    fun clean(s: String) = s.replace(Regex("""[\\/:*?"<>|\x00-\x1F]"""), "_").trim().take(80)
    val a = clean(artist)
    val t = clean(title)
    val name = when {
        a.isEmpty() && t.isEmpty() -> "song"
        a.isEmpty() -> t
        t.isEmpty() -> a
        else -> "$a - $t"
    }
    return "$name.mp3"
}

/**
 * An ID3v2.3 tag (title, artist, front cover) to put in front of the MP3:
 * what Spotify and the phone's music apps show.
 */
fun id3Tag(title: String, artist: String, jpeg: ByteArray?): ByteArray {
    val frames = ByteArrayOutputStream()
    fun frame(id: String, body: ByteArray) {
        frames.write(id.toByteArray(Charsets.ISO_8859_1))
        val n = body.size
        frames.write(byteArrayOf((n ushr 24).toByte(), (n ushr 16).toByte(), (n ushr 8).toByte(), n.toByte(), 0, 0))
        frames.write(body)
    }
    // Encoding 1: UTF-16 with a byte-order mark (any language).
    fun text(s: String) = byteArrayOf(1) + s.toByteArray(Charsets.UTF_16)
    frame("TIT2", text(title))
    frame("TPE1", text(artist))
    if (jpeg != null) {
        val body = ByteArrayOutputStream()
        body.write(0)  // text encoding of the description: Latin-1
        body.write("image/jpeg".toByteArray(Charsets.ISO_8859_1))
        body.write(0)
        body.write(3)  // picture type: front cover
        body.write(0)  // empty description
        body.write(jpeg)
        frame("APIC", body.toByteArray())
    }
    val n = frames.size()
    val header = byteArrayOf(
        'I'.code.toByte(), 'D'.code.toByte(), '3'.code.toByte(), 3, 0, 0,
        ((n ushr 21) and 0x7F).toByte(), ((n ushr 14) and 0x7F).toByte(), ((n ushr 7) and 0x7F).toByte(), (n and 0x7F).toByte(),
    )
    return header + frames.toByteArray()
}
