package io.github.catdesufr.catberry.install

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.Settings
import androidx.core.content.FileProvider
import io.github.catdesufr.catberry.data.Release
import io.github.catdesufr.catberry.data.sha256
import java.io.File

/** Updates the app itself: download the APK, check it, hand it to Android's installer. */
object SelfUpdater {
    const val ASSET = "catberry-android.apk"

    sealed interface Result {
        data object Started : Result
        data object NeedsPermission : Result
        data object ChecksumMismatch : Result
        data class Failed(val message: String) : Result
    }

    fun canInstall(context: Context) = context.packageManager.canRequestPackageInstalls()

    fun permissionIntent(context: Context) =
        Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:${context.packageName}"))

    suspend fun update(context: Context, release: Release, sums: Map<String, String>): Result {
        if (!canInstall(context)) return Result.NeedsPermission
        val url = release.assets[ASSET] ?: return Result.Failed("${release.name} has no APK")
        val bytes = try { Downloader.bytes(url) } catch (e: Exception) { return Result.Failed(e.message ?: "download failed") }
        if (sums[ASSET]?.lowercase() != sha256(bytes)) return Result.ChecksumMismatch
        val dir = File(context.cacheDir, "updates").apply { mkdirs() }
        val apk = File(dir, "catberry.apk").apply { writeBytes(bytes) }
        val uri = FileProvider.getUriForFile(context, "${context.packageName}.files", apk)
        context.startActivity(
            Intent(Intent.ACTION_VIEW).setDataAndType(uri, "application/vnd.android.package-archive")
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK),
        )
        return Result.Started
    }
}
