package io.github.catdesufr.catberry.install

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.DocumentsContract
import androidx.documentfile.provider.DocumentFile

/** Geode's mods folder, reached through a folder the user picked once (no broad storage permission). */
object GeodeFolder {
    const val GEODE_PACKAGE = "com.geode.launcher"
    private const val MODS_PATH = "Android/media/com.geode.launcher/game/geode/mods"

    /** Opens Android's folder picker at Geode's mods folder. */
    fun pickIntent(): Intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).apply {
        putExtra(
            DocumentsContract.EXTRA_INITIAL_URI,
            DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", "primary:$MODS_PATH"),
        )
        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
    }

    /** Keeps access to the picked folder across restarts. */
    fun remember(context: Context, tree: Uri) {
        context.contentResolver.takePersistableUriPermission(
            tree, Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
        )
    }

    fun hasGrant(context: Context, tree: Uri?): Boolean =
        tree != null && context.contentResolver.persistedUriPermissions.any { it.uri == tree && it.isWritePermission }

    fun geodeInstalled(context: Context): Boolean =
        runCatching { context.packageManager.getPackageInfo(GEODE_PACKAGE, 0) }.isSuccess
}

/**
 * The mods folder inside the picked tree. The user may pick `mods` itself or a
 * folder above it (Geode's folder, `game`, `geode`): we walk down to `mods`.
 */
class SafModsDir(private val context: Context, private val tree: Uri?) : ModsDir {
    private fun mods(): DocumentFile? {
        if (tree == null || !GeodeFolder.hasGrant(context, tree)) return null
        var dir = DocumentFile.fromTreeUri(context, tree) ?: return null
        if (!dir.isDirectory) return null
        if (dir.name != "mods") {
            for (part in listOf("game", "geode", "mods")) {
                if (dir.name == "mods") break
                dir.findFile(part)?.takeIf { it.isDirectory }?.let { dir = it }
            }
        }
        return dir.takeIf { it.name == "mods" && it.canWrite() }
    }

    override fun exists() = mods() != null

    override fun read(name: String): ByteArray? = mods()?.findFile(name)?.let { f ->
        context.contentResolver.openInputStream(f.uri)?.use { it.readBytes() }
    }

    override fun write(name: String, bytes: ByteArray) {
        val dir = mods() ?: error("Geode's mods folder isn't available")
        val part = "$name.part"
        dir.findFile(part)?.delete()
        val tmp = dir.createFile("application/octet-stream", part) ?: error("couldn't create $part")
        try {
            context.contentResolver.openOutputStream(tmp.uri, "wt")?.use { it.write(bytes) } ?: error("couldn't open $part")
            dir.findFile(name)?.delete()
            if (!tmp.renameTo(name)) error("couldn't rename $part")
        } catch (e: Exception) {
            tmp.delete()
            throw e
        }
    }

    override fun delete(name: String): Boolean = mods()?.findFile(name)?.delete() ?: false
}
