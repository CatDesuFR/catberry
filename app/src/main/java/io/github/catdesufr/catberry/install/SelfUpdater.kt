package io.github.catdesufr.catberry.install

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.Settings
import androidx.core.content.FileProvider
import io.github.catdesufr.catberry.data.Release
import io.github.catdesufr.catberry.data.sha256
import java.io.File

/** A phone app catberry installs: the app itself, and the ac and mtools apps. */
data class PhoneApp(val id: String, val name: String, val pkg: String, val tagPrefix: String, val asset: String, val what: String, val title: String = "")

val SELF = PhoneApp("app", "catberry app", "io.github.catdesufr.catberry", "android", "catberry-android.apk", "")
val PHONE_TOOLS = listOf(
    PhoneApp("spotifyao", "spotifyao", "io.github.catdesufr.catberry.spotifyao", "spotifyao-android", "catberry-spotifyao.apk",
        "Saves SoundCloud songs and your audio files as MP3s Spotify can play, and edits their title, artist and cover.", "Songs For Spotify"),
    PhoneApp("ac", "ac", "io.github.catdesufr.catberry.ac", "ac-android", "catberry-ac.apk",
        "Autoclicker: taps one spot for you at the rate you choose.", "Autoclicker"),
    PhoneApp("mtools", "mtools", "io.github.catdesufr.catberry.mtools", "mtools-android", "catberry-mtools.apk",
        "Macros: records taps and swipes, plays them once or on repeat.", "Macros"),
)

/** Installs or updates an APK: download it, check it, hand it to Android's installer. */
object SelfUpdater {
    const val ASSET = "catberry-android.apk"

    /** The installed version of [pkg], or null. */
    fun installedVersion(context: Context, pkg: String): String? =
        runCatching { context.packageManager.getPackageInfo(pkg, 0).versionName }.getOrNull()

    sealed interface Result {
        data object Started : Result
        data object NeedsPermission : Result
        data object ChecksumMismatch : Result
        data class Failed(val message: String) : Result
    }

    fun canInstall(context: Context) = context.packageManager.canRequestPackageInstalls()

    fun permissionIntent(context: Context) =
        Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:${context.packageName}"))

    suspend fun update(context: Context, release: Release, sums: Map<String, String>, asset: String = ASSET): Result {
        if (!canInstall(context)) return Result.NeedsPermission
        val url = release.assets[asset] ?: return Result.Failed("${release.name} has no APK")
        val bytes = try { Downloader.bytes(url) } catch (e: Exception) { return Result.Failed(e.message ?: "download failed") }
        if (sums[asset]?.lowercase() != sha256(bytes)) return Result.ChecksumMismatch
        val dir = File(context.cacheDir, "updates").apply { mkdirs() }
        val apk = File(dir, asset).apply { writeBytes(bytes) }
        val uri = FileProvider.getUriForFile(context, "${context.packageName}.files", apk)
        context.startActivity(
            Intent(Intent.ACTION_VIEW).setDataAndType(uri, "application/vnd.android.package-archive")
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK),
        )
        return Result.Started
    }
}
