package io.github.catdesufr.catberry.spotifyao

import android.app.RecoverableSecurityException
import android.content.ContentUris
import android.content.ContentValues
import android.content.Context
import android.content.IntentSender
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.media.MediaMetadataRetriever
import android.net.Uri
import android.os.Build
import android.provider.MediaStore
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.ByteArrayOutputStream
import java.io.File

data class Song(val uri: Uri, val name: String, val title: String, val artist: String)

/** Android wants the person's OK before changing a file another install made: show [sender], then try again. */
class NeedsPermission(val sender: IntentSender) : Exception()

/** The songs in Music/spotifyao, and changing them. */
object Library {
    private val collection: Uri = MediaStore.Audio.Media.EXTERNAL_CONTENT_URI

    suspend fun list(ctx: Context): List<Song> = withContext(Dispatchers.IO) {
        val (where, arg) = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            "${MediaStore.Audio.Media.RELATIVE_PATH} LIKE ?" to "Music/${SongSaver.FOLDER}/%"
        } else {
            @Suppress("DEPRECATION")
            "${MediaStore.Audio.Media.DATA} LIKE ?" to "%/Music/${SongSaver.FOLDER}/%"
        }
        val cols = arrayOf(MediaStore.Audio.Media._ID, MediaStore.Audio.Media.DISPLAY_NAME, MediaStore.Audio.Media.TITLE, MediaStore.Audio.Media.ARTIST)
        val out = mutableListOf<Song>()
        ctx.contentResolver.query(collection, cols, where, arrayOf(arg), "${MediaStore.Audio.Media.DATE_ADDED} DESC")?.use { c ->
            while (c.moveToNext()) {
                val artist = c.getString(3).orEmpty().takeUnless { it == "<unknown>" } ?: ""
                out += Song(ContentUris.withAppendedId(collection, c.getLong(0)), c.getString(1).orEmpty(), c.getString(2).orEmpty(), artist)
            }
        }
        out
    }

    /** The song's cover, small, for the list (null: none). */
    suspend fun cover(ctx: Context, uri: Uri, px: Int = 160): Bitmap? = withContext(Dispatchers.IO) {
        runCatching {
            val bytes = MediaMetadataRetriever().run {
                try { setDataSource(ctx, uri); embeddedPicture } finally { release() }
            } ?: return@runCatching null
            val o = BitmapFactory.Options().apply { inJustDecodeBounds = true }
            BitmapFactory.decodeByteArray(bytes, 0, bytes.size, o)
            o.inSampleSize = generateSequence(1) { it * 2 }.first { o.outWidth / (it * 2) < px }
            o.inJustDecodeBounds = false
            BitmapFactory.decodeByteArray(bytes, 0, bytes.size, o)
        }.getOrNull()
    }

    /** A picked picture as a cover: JPEG, at most 600 px. */
    suspend fun coverFromImage(ctx: Context, image: Uri): ByteArray = withContext(Dispatchers.IO) {
        val bmp = ctx.contentResolver.openInputStream(image)!!.use { BitmapFactory.decodeStream(it) } ?: throw SongError("That picture can't be read.")
        val scale = 600f / maxOf(bmp.width, bmp.height)
        val sized = if (scale < 1f) Bitmap.createScaledBitmap(bmp, (bmp.width * scale).toInt(), (bmp.height * scale).toInt(), true) else bmp
        ByteArrayOutputStream().also { sized.compress(Bitmap.CompressFormat.JPEG, 90, it) }.toByteArray()
    }

    /** Asks Android for the OK to change or delete [uri] when it belongs to an earlier install. */
    private fun permission(ctx: Context, uri: Uri, delete: Boolean, e: SecurityException): NeedsPermission {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            val pi = if (delete) MediaStore.createDeleteRequest(ctx.contentResolver, listOf(uri))
            else MediaStore.createWriteRequest(ctx.contentResolver, listOf(uri))
            return NeedsPermission(pi.intentSender)
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q && e is RecoverableSecurityException) return NeedsPermission(e.userAction.actionIntent.intentSender)
        throw e
    }

    /** New title, artist and (if given) cover, written into the file itself: Spotify reads them from there. */
    suspend fun retag(ctx: Context, song: Song, title: String, artist: String, newCover: ByteArray?) = withContext(Dispatchers.IO) {
        val cr = ctx.contentResolver
        val cover = newCover ?: runCatching {
            MediaMetadataRetriever().run { try { setDataSource(ctx, song.uri); embeddedPicture } finally { release() } }
        }.getOrNull()
        // The sound without its old tag, kept aside while the file is rewritten.
        val audio = File.createTempFile("retag", ".mp3", ctx.cacheDir)
        try {
            cr.openInputStream(song.uri)!!.buffered().use { input -> SongSaver.skipId3(input); audio.outputStream().use { input.copyTo(it) } }
            try {
                cr.openOutputStream(song.uri, "wt")!!.use { out ->
                    out.write(id3Tag(title, artist, cover?.takeIf { SongSaver.isJpeg(it) }))
                    audio.inputStream().use { it.copyTo(out) }
                }
            } catch (e: SecurityException) {
                throw permission(ctx, song.uri, delete = false, e)
            }
            runCatching {
                cr.update(song.uri, ContentValues().apply {
                    put(MediaStore.Audio.Media.TITLE, title)
                    put(MediaStore.Audio.Media.ARTIST, artist)
                }, null, null)
            }
        } finally {
            audio.delete()
        }
    }

    suspend fun delete(ctx: Context, song: Song) = withContext(Dispatchers.IO) {
        try {
            ctx.contentResolver.delete(song.uri, null, null)
        } catch (e: SecurityException) {
            throw permission(ctx, song.uri, delete = true, e)
        }
    }
}
