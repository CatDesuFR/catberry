package io.github.catdesufr.catberry.install

import io.github.catdesufr.catberry.data.Release
import io.github.catdesufr.catberry.data.geodeVersion
import io.github.catdesufr.catberry.data.sha256
import java.io.ByteArrayInputStream

/** Geode's mods folder (or a stand-in in tests). */
interface ModsDir {
    fun exists(): Boolean
    fun read(name: String): ByteArray?
    /** Replaces the file in one step: never leaves a half-written file. */
    fun write(name: String, bytes: ByteArray)
    fun delete(name: String): Boolean
}

sealed interface InstallResult {
    data object Ok : InstallResult
    data object NoFolder : InstallResult
    data object ChecksumMismatch : InstallResult
    data class Failed(val message: String) : InstallResult
}

/** Installs, updates and removes cbmm's Android build in Geode's mods folder. */
class ModInstaller(private val dir: ModsDir, private val download: suspend (String) -> ByteArray) {
    companion object {
        const val ASSET = "catdesu.cats-mod-menu-android.geode"
        const val INSTALLED_NAME = "catdesu.cats-mod-menu.geode"
    }

    suspend fun install(release: Release, sums: Map<String, String>): InstallResult {
        if (!dir.exists()) return InstallResult.NoFolder
        val url = release.assets[ASSET] ?: return InstallResult.Failed("${release.name} has no Android build")
        val bytes = try {
            download(url)
        } catch (e: Exception) {
            return InstallResult.Failed("Couldn't download it: ${e.message ?: e.javaClass.simpleName}")
        }
        val expected = sums[ASSET] ?: return InstallResult.ChecksumMismatch
        if (sha256(bytes) != expected.lowercase()) return InstallResult.ChecksumMismatch
        return try {
            dir.write(INSTALLED_NAME, bytes)
            InstallResult.Ok
        } catch (e: Exception) {
            InstallResult.Failed("Couldn't write to Geode's mods folder: ${e.message ?: e.javaClass.simpleName}")
        }
    }

    fun remove(): Boolean = dir.exists() && dir.delete(INSTALLED_NAME)

    fun installedVersion(): String? =
        if (!dir.exists()) null else dir.read(INSTALLED_NAME)?.let { geodeVersion(ByteArrayInputStream(it)) }
}
