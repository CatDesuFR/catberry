package io.github.catdesufr.catberry.spotifyao

import android.content.ContentValues
import android.content.Context
import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import android.media.MediaMetadataRetriever
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import android.provider.OpenableColumns
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.Json
import kotlinx.coroutines.CancellationException
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.contentOrNull
import okhttp3.HttpUrl.Companion.toHttpUrl
import okhttp3.Request
import java.io.BufferedOutputStream
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.nio.ByteOrder
import kotlin.coroutines.coroutineContext

/** A message meant for the person (the link isn't a song, a preview only...). */
class SongError(message: String) : IOException(message)

/**
 * spotifyao on the phone: SoundCloud songs and the person's own audio files
 * become MP3s (title, artist, cover) in Music/spotifyao, where Spotify's
 * "Show audio files from this device" finds them.
 */
object SongSaver {
    const val FOLDER = "spotifyao"
    private const val UA = "Mozilla/5.0 (Linux; Android 14) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Mobile Safari/537.36"
    private var clientId: String? = null
    private val http = okhttp3.OkHttpClient.Builder()
        .connectTimeout(15, java.util.concurrent.TimeUnit.SECONDS)
        .readTimeout(60, java.util.concurrent.TimeUnit.SECONDS)
        .build()

    // ------------------------------------------------------------ SoundCloud

    /** Saves the song (or every song of the playlist) behind [link]; returns the saved files' names. */
    suspend fun fromSoundCloud(ctx: Context, link: String, progress: (String) -> Unit): List<String> = withContext(Dispatchers.IO) {
        var check = checkSoundCloudLink(link)
        val short = (check as? LinkCheck.Ok)?.url
        if (short != null && short.startsWith("https://on.soundcloud.com/")) {
            // Short link: where it leads is the real address (a song or a playlist, maybe private).
            progress("Looking up the link...")
            check = checkSoundCloudLink(get(short).use { it.request.url.toString() })
            if (check !is LinkCheck.Ok && check !is LinkCheck.Set) throw SongError("That short link doesn't lead to a song.")
        }
        val url = when (val c = check) {
            is LinkCheck.Ok -> c.url
            is LinkCheck.Set -> c.url
            LinkCheck.NotTrack -> throw SongError("That link is a SoundCloud page, not a song or a playlist.")
            LinkCheck.Invalid -> throw SongError("That isn't a SoundCloud link.")
        }
        progress("Looking up the song...")
        val obj = resolve(url)
        when (obj.str("kind")) {
            "track" -> listOf(saveTrack(ctx, parseTrack(obj) ?: throw IOException("unexpected answer"), progress))
            "playlist", "system-playlist" -> savePlaylist(ctx, obj, progress)
            else -> throw SongError("That link isn't a song or a playlist.")
        }
    }

    /** Every song of a set, one after another; the ones that can't be saved are skipped. */
    private suspend fun savePlaylist(ctx: Context, set: JsonObject, progress: (String) -> Unit): List<String> {
        val ids = playlistTrackIds(set)
        if (ids.isEmpty()) throw SongError("That playlist is empty (or its songs are private).")
        val title = playlistTitle(set)
        val tracks = ids.chunked(50).flatMap { chunk ->
            val b = "https://api-v2.soundcloud.com/tracks".toHttpUrl().newBuilder()
                .addQueryParameter("ids", chunk.joinToString(",")).addQueryParameter("client_id", clientId)
            set.str("secret_token")?.let { b.addQueryParameter("playlistId", set.str("id")).addQueryParameter("playlistSecretToken", it) }
            (Json.parseToJsonElement(get(b.build().toString()).use { it.body!!.string() }) as? JsonArray).orEmpty()
                .mapNotNull { (it as? JsonObject)?.let(::parseTrack) }
        }
        val saved = mutableListOf<String>()
        var firstProblem: String? = null
        tracks.forEachIndexed { i, t ->
            try {
                saved += saveTrack(ctx, t) { m -> progress("$title: song ${i + 1} of ${tracks.size}. $m") }
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                if (firstProblem == null) firstProblem = e.message
            }
        }
        if (saved.isEmpty()) throw SongError(firstProblem ?: "None of the playlist's songs could be saved.")
        return saved
    }

    /** One song: the artist's own download if there is one, else the stream. Returns the saved name. */
    private suspend fun saveTrack(ctx: Context, track: TrackInfo, progress: (String) -> Unit): String {
        val cover = track.artwork?.let { runCatching { bytes(it) }.getOrNull() }
        val tmp = File.createTempFile("song", ".bin", ctx.cacheDir)
        val mp3 = File.createTempFile("song", ".mp3", ctx.cacheDir)
        // The artist's own download first: the file they chose to share.
        if (track.officialDownload && track.id != 0L) {
            val official = runCatching {
                val link = json("https://api-v2.soundcloud.com/tracks/${track.id}/download?client_id=$clientId" + (track.secretToken?.let { "&secret_token=$it" } ?: "")).str("redirectUri")
                    ?: throw IOException("no download link")
                progress("Downloading ${track.title} (the artist's download)...")
                download(link, tmp)
                if (looksLikeMp3(tmp)) tmp.copyTo(mp3, overwrite = true)
                else FileOutputStream(mp3).use { out -> transcode({ setDataSource(tmp.path) }, out) { progress("Converting to MP3... $it%") } }
                progress("Saving...")
                save(ctx, songFileName(track.artist, track.title), track.title, track.artist, cover, mp3)
            }
            tmp.delete()
            official.getOrNull()?.let { mp3.delete(); return it }
            // Didn't work (limit reached, odd format): fall back to the stream.
        }
        if (track.previewOnly) throw SongError("SoundCloud only gives a 30-second preview of \"${track.title}\" (Go+), so it can't be saved.")
        val stream = track.stream ?: throw SongError(
            if (track.encrypted) "SoundCloud only plays \"${track.title}\" in its own player (the audio is encrypted), so it can't be saved."
            else "SoundCloud doesn't offer \"${track.title}\" in a form the phone can save.")
        val media = json(withKey(stream.url, track)).str("url") ?: throw IOException("SoundCloud gave no audio address")
        try {
            when (stream.kind) {
                StreamKind.Mp3File -> {
                    progress("Downloading ${track.title}...")
                    download(media, mp3)
                }
                StreamKind.Mp3Hls -> downloadPieces(media, mp3, track.title, progress)
                StreamKind.AacHls -> {
                    downloadPieces(media, tmp, track.title, progress)
                    FileOutputStream(mp3).use { out -> transcode({ setDataSource(tmp.path) }, out) { progress("Converting to MP3... $it%") } }
                }
            }
            progress("Saving...")
            return save(ctx, songFileName(track.artist, track.title), track.title, track.artist, cover, mp3)
        } finally {
            tmp.delete()
            mp3.delete()
        }
    }

    private suspend fun resolve(url: String): JsonObject {
        for (attempt in 0..1) {
            val id = clientId ?: findKey().also { clientId = it }
            val api = "https://api-v2.soundcloud.com/resolve".toHttpUrl().newBuilder()
                .addQueryParameter("url", url).addQueryParameter("client_id", id).build().toString()
            val r = http.newCall(Request.Builder().url(api).header("User-Agent", UA).build()).execute()
            r.use {
                when {
                    it.code == 401 || it.code == 403 -> clientId = null  // the key changed: find the new one once
                    it.code == 404 -> throw SongError("SoundCloud can't find that song (deleted or private).")
                    !it.isSuccessful -> throw IOException("SoundCloud answered ${it.code}")
                    else -> {
                        return Json.parseToJsonElement(it.body!!.string()) as? JsonObject ?: throw IOException("unexpected answer")
                    }
                }
            }
        }
        throw IOException("SoundCloud refused the request")
    }

    /** The key SoundCloud's own web player uses, read from its scripts (newest last). */
    private fun findKey(): String {
        val html = get("https://soundcloud.com/").use { it.body!!.string() }
        for (script in assetScripts(html).reversed()) {
            val js = runCatching { get(script).use { it.body!!.string() } }.getOrNull() ?: continue
            findClientId(js)?.let { return it }
        }
        throw IOException("couldn't read SoundCloud's player")
    }

    private fun withKey(url: String, track: TrackInfo): String {
        val b = url.toHttpUrl().newBuilder().addQueryParameter("client_id", clientId)
        track.authorization?.let { b.addQueryParameter("track_authorization", it) }
        track.secretToken?.let { b.addQueryParameter("secret_token", it) }
        return b.build().toString()
    }

    private suspend fun downloadPieces(playlist: String, to: File, title: String, progress: (String) -> Unit) {
        val m3u8 = get(playlist).use { it.body!!.string() }
        val pieces = hlsSegments(m3u8, playlist)
        if (pieces.isEmpty()) throw IOException("empty playlist")
        BufferedOutputStream(FileOutputStream(to)).use { out ->
            pieces.forEachIndexed { i, p ->
                coroutineContext.ensureActive()
                progress("Downloading $title... ${(i + 1) * 100 / pieces.size}%")
                get(p).use { r -> r.body!!.byteStream().copyTo(out) }
            }
        }
    }

    private fun get(url: String): okhttp3.Response {
        val r = http.newCall(Request.Builder().url(url).header("User-Agent", UA).build()).execute()
        if (!r.isSuccessful) {
            r.close()
            throw IOException("HTTP ${r.code}")
        }
        return r
    }

    /** An MP3 starts with an ID3 tag or an MPEG audio frame. */
    private fun looksLikeMp3(f: File): Boolean = f.inputStream().use { i ->
        val h = ByteArray(3)
        i.read(h) == 3 && (String(h, Charsets.ISO_8859_1) == "ID3" || ((h[0].toInt() and 0xFF) == 0xFF && (h[1].toInt() and 0xE0) == 0xE0))
    }

    private fun bytes(url: String): ByteArray = get(url).use { it.body!!.bytes() }
    private fun download(url: String, to: File) = get(url).use { r -> FileOutputStream(to).use { r.body!!.byteStream().copyTo(it) } }
    private fun json(url: String): JsonObject = Json.parseToJsonElement(get(url).use { it.body!!.string() }) as JsonObject
    private fun JsonObject.str(key: String): String? = (this[key] as? JsonPrimitive)?.contentOrNull

    // ------------------------------------------------------------ Files

    /** Saves the person's own audio file [uri] (MP3 copied, anything else converted); returns the saved name. */
    suspend fun fromFile(ctx: Context, uri: Uri, progress: (String) -> Unit): String = withContext(Dispatchers.IO) {
        val shown = ctx.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
            if (it.moveToFirst()) it.getString(0) else null
        } ?: "song"
        val base = shown.substringBeforeLast('.', shown)
        var title = base
        var artist = ""
        var cover: ByteArray? = null
        runCatching {
            MediaMetadataRetriever().apply {
                setDataSource(ctx, uri)
                extractMetadata(MediaMetadataRetriever.METADATA_KEY_TITLE)?.takeIf { it.isNotBlank() }?.let { title = it }
                extractMetadata(MediaMetadataRetriever.METADATA_KEY_ARTIST)?.takeIf { it.isNotBlank() }?.let { artist = it }
                cover = embeddedPicture
                release()
            }
        }
        val isMp3 = shown.endsWith(".mp3", ignoreCase = true) || ctx.contentResolver.getType(uri) == "audio/mpeg"
        val name = if (artist.isEmpty()) songFileName("", base) else songFileName(artist, title)
        if (isMp3) {
            progress("Copying $shown...")
            // An MP3 keeps its own tags: copied as is.
            return@withContext saveStream(ctx, name, title, artist) { out ->
                ctx.contentResolver.openInputStream(uri)!!.use { it.copyTo(out) }
            }
        }
        val mp3 = File.createTempFile("song", ".mp3", ctx.cacheDir)
        try {
            FileOutputStream(mp3).use { out -> transcode({ setDataSource(ctx, uri, null) }, out) { progress("Converting $shown to MP3... $it%") } }
            save(ctx, name, title, artist, cover, mp3)
        } finally {
            mp3.delete()
        }
    }

    // ------------------------------------------------------------ Converting

    /** Decodes the first audio track (with the phone's own decoders) and encodes it to MP3. */
    private suspend fun transcode(open: MediaExtractor.() -> Unit, out: OutputStream, percent: (Int) -> Unit) {
        val ex = MediaExtractor()
        try {
            ex.open()
            val track = (0 until ex.trackCount).firstOrNull { ex.getTrackFormat(it).getString(MediaFormat.KEY_MIME)?.startsWith("audio/") == true }
                ?: throw SongError("No audio in that file.")
            ex.selectTrack(track)
            val format = ex.getTrackFormat(track)
            val duration = if (format.containsKey(MediaFormat.KEY_DURATION)) format.getLong(MediaFormat.KEY_DURATION) else 0L
            val codec = MediaCodec.createDecoderByType(format.getString(MediaFormat.KEY_MIME)!!)
            codec.configure(format, null, null, 0)
            codec.start()
            val buffered = BufferedOutputStream(out, 1 shl 16)
            var enc: Mp3Encoder? = null
            var channels = 2
            var shorts = ShortArray(0)
            val info = MediaCodec.BufferInfo()
            var inputDone = false
            var lastPercent = -1
            try {
                while (true) {
                    coroutineContext.ensureActive()
                    if (!inputDone) {
                        val i = codec.dequeueInputBuffer(10_000)
                        if (i >= 0) {
                            val n = ex.readSampleData(codec.getInputBuffer(i)!!, 0)
                            if (n < 0) {
                                codec.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                                inputDone = true
                            } else {
                                codec.queueInputBuffer(i, 0, n, ex.sampleTime, 0)
                                if (duration > 0) {
                                    val p = (ex.sampleTime * 100 / duration).toInt().coerceIn(0, 99)
                                    if (p != lastPercent) { lastPercent = p; percent(p) }
                                }
                                ex.advance()
                            }
                        }
                    }
                    val o = codec.dequeueOutputBuffer(info, 10_000)
                    if (enc == null && (o == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED || o >= 0)) {
                        val f = codec.outputFormat
                        channels = f.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
                        enc = Mp3Encoder(f.getInteger(MediaFormat.KEY_SAMPLE_RATE), channels.coerceAtMost(2), buffered)
                    }
                    if (o >= 0) {
                        if (info.size > 0) {
                            val buf = codec.getOutputBuffer(o)!!.order(ByteOrder.nativeOrder())
                            buf.position(info.offset)
                            buf.limit(info.offset + info.size)
                            val n = info.size / 2
                            if (shorts.size < n) shorts = ShortArray(n)
                            buf.asShortBuffer().get(shorts, 0, n)
                            if (channels <= 2) {
                                enc!!.write(shorts, 0, n - n % channels)
                            } else {
                                // More than stereo: keep the front left and right.
                                val frames = n / channels
                                val two = ShortArray(frames * 2)
                                for (k in 0 until frames) {
                                    two[k * 2] = shorts[k * channels]
                                    two[k * 2 + 1] = shorts[k * channels + 1]
                                }
                                enc!!.write(two, 0, two.size)
                            }
                        }
                        codec.releaseOutputBuffer(o, false)
                        if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) break
                    }
                }
                enc?.finish() ?: throw SongError("The phone couldn't decode that audio.")
                buffered.flush()
                percent(100)
            } finally {
                codec.stop()
                codec.release()
            }
        } finally {
            ex.release()
        }
    }

    // ------------------------------------------------------------ Saving

    /** [mp3] with a fresh tag in front (any tag it had is dropped). */
    private fun save(ctx: Context, name: String, title: String, artist: String, cover: ByteArray?, mp3: File): String =
        saveStream(ctx, name, title, artist) { out ->
            out.write(id3Tag(title, artist, cover?.takeIf { isJpeg(it) }))
            mp3.inputStream().buffered().use { input ->
                skipId3(input)
                input.copyTo(out)
            }
        }

    internal fun isJpeg(b: ByteArray) = b.size > 3 && b[0] == 0xFF.toByte() && b[1] == 0xD8.toByte()

    internal fun skipId3(input: InputStream) {
        input.mark(10)
        val h = ByteArray(10)
        if (input.read(h) == 10 && h[0] == 'I'.code.toByte() && h[1] == 'D'.code.toByte() && h[2] == '3'.code.toByte()) {
            val size = ((h[6].toInt() and 0x7F) shl 21) or ((h[7].toInt() and 0x7F) shl 14) or ((h[8].toInt() and 0x7F) shl 7) or (h[9].toInt() and 0x7F)
            var left = size.toLong()
            while (left > 0) {
                val s = input.skip(left)
                if (s <= 0) break
                left -= s
            }
        } else {
            input.reset()
        }
    }

    /** Writes a new MP3 into Music/spotifyao; returns its name. */
    private fun saveStream(ctx: Context, name: String, title: String, artist: String, write: (OutputStream) -> Unit): String {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            val values = ContentValues().apply {
                put(MediaStore.Audio.Media.DISPLAY_NAME, name)
                put(MediaStore.Audio.Media.MIME_TYPE, "audio/mpeg")
                put(MediaStore.Audio.Media.RELATIVE_PATH, "${Environment.DIRECTORY_MUSIC}/$FOLDER")
                put(MediaStore.Audio.Media.TITLE, title)
                if (artist.isNotEmpty()) put(MediaStore.Audio.Media.ARTIST, artist)
                put(MediaStore.Audio.Media.IS_MUSIC, 1)
                put(MediaStore.Audio.Media.IS_PENDING, 1)
            }
            val cr = ctx.contentResolver
            val item = cr.insert(MediaStore.Audio.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY), values)
                ?: throw IOException("couldn't create the file in Music")
            try {
                cr.openOutputStream(item)!!.use { write(it) }
                cr.update(item, ContentValues().apply { put(MediaStore.Audio.Media.IS_PENDING, 0) }, null, null)
            } catch (e: Throwable) {
                cr.delete(item, null, null)
                throw e
            }
            // MediaStore may have added " (1)" to an existing name.
            return cr.query(item, arrayOf(MediaStore.Audio.Media.DISPLAY_NAME), null, null, null)?.use {
                if (it.moveToFirst()) it.getString(0) else null
            } ?: name
        }
        // Android 9 and older: the folder itself (needs the storage permission, asked for in the app).
        @Suppress("DEPRECATION")
        val dir = File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_MUSIC), FOLDER)
        dir.mkdirs()
        var file = File(dir, name)
        var n = 1
        while (file.exists()) file = File(dir, "${name.removeSuffix(".mp3")} (${n++}).mp3")
        try {
            FileOutputStream(file).use { write(it) }
        } catch (e: Throwable) {
            file.delete()
            throw e
        }
        android.media.MediaScannerConnection.scanFile(ctx, arrayOf(file.path), arrayOf("audio/mpeg"), null)
        return file.name
    }
}
