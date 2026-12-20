package io.github.catdesufr.catberry.ui

import android.app.Application
import android.content.Context
import android.net.Uri
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.longPreferencesKey
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import io.github.catdesufr.catberry.BuildConfig
import io.github.catdesufr.catberry.data.Creator
import io.github.catdesufr.catberry.data.Release
import io.github.catdesufr.catberry.data.compareVersions
import io.github.catdesufr.catberry.data.newest
import io.github.catdesufr.catberry.data.parseCreators
import io.github.catdesufr.catberry.data.parseReleases
import io.github.catdesufr.catberry.data.parseSha256Sums
import io.github.catdesufr.catberry.data.versionOf
import io.github.catdesufr.catberry.install.Downloader
import io.github.catdesufr.catberry.install.GeodeFolder
import io.github.catdesufr.catberry.install.InstallResult
import io.github.catdesufr.catberry.install.ModInstaller
import io.github.catdesufr.catberry.install.SafModsDir
import io.github.catdesufr.catberry.install.SelfUpdater
import io.github.catdesufr.catberry.install.SongError
import io.github.catdesufr.catberry.install.SongSaver
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

private val Context.store by preferencesDataStore("catberry")
private val K_TREE = stringPreferencesKey("geode_tree")
private val K_RELEASES = stringPreferencesKey("releases_json")
private val K_CHECKED = longPreferencesKey("releases_checked")
private val K_CREATORS = stringPreferencesKey("creators_json")

const val REPO = "CatDesuFR/catberry"
private const val RELEASES_URL = "https://api.github.com/repos/$REPO/releases?per_page=100"
private const val CREATORS_URL = "https://raw.githubusercontent.com/$REPO/main/creators/creators.json"
private const val HOUR_MS = 60 * 60 * 1000L

data class ModState(
    val geodeInstalled: Boolean = false,
    val folderGranted: Boolean = false,
    val installed: String? = null,
)

class AppState(app: Application) : AndroidViewModel(app) {
    private val ctx get() = getApplication<Application>()

    private val _releases = MutableStateFlow<List<Release>>(emptyList())
    val releases: StateFlow<List<Release>> = _releases
    private val _creators = MutableStateFlow<List<Creator>>(emptyList())
    val creators: StateFlow<List<Creator>> = _creators
    private val _mod = MutableStateFlow(ModState())
    val mod: StateFlow<ModState> = _mod
    /** "Couldn't reach GitHub" while the shown data is from the cache. */
    private val _offline = MutableStateFlow(false)
    val offline: StateFlow<Boolean> = _offline
    private val _busy = MutableStateFlow<String?>(null)
    val busy: StateFlow<String?> = _busy
    private val _message = MutableStateFlow<String?>(null)
    val message: StateFlow<String?> = _message
    /** The creators list couldn't be fetched (and nothing is cached). */
    private val _creatorsFailed = MutableStateFlow(false)
    val creatorsFailed: StateFlow<Boolean> = _creatorsFailed

    private var tree: Uri? = null

    val appVersion: String = BuildConfig.VERSION_NAME

    init {
        viewModelScope.launch {
            val p = ctx.store.data.first()
            tree = p[K_TREE]?.let(Uri::parse)
            p[K_RELEASES]?.let { runCatching { _releases.value = parseReleases(it) } }
            p[K_CREATORS]?.let { s -> parseCreators(s).onSuccess { _creators.value = it } }
            refreshMod()
            refresh(force = false)
            loadCreators()
        }
    }

    fun consumeMessage() { _message.value = null }
    fun say(text: String) { _message.value = text }

    // ------------------------------------------------------------ spotifyao

    /** Songs saved this session, newest first (shown under the spotifyao section). */
    private val _saved = MutableStateFlow<List<String>>(emptyList())
    val saved: StateFlow<List<String>> = _saved

    private fun songJob(work: suspend ((String) -> Unit) -> List<String>) = viewModelScope.launch {
        if (_busy.value != null) {
            _message.value = "Wait for the current task to finish."
            return@launch
        }
        _busy.value = "Starting..."
        try {
            val names = work { _busy.value = it }
            _saved.value = names.reversed() + _saved.value
            _message.value = if (names.size == 1) "Saved ${names[0]} to Music/${SongSaver.FOLDER}" else "Saved ${names.size} songs to Music/${SongSaver.FOLDER}"
        } catch (e: SongError) {
            _message.value = e.message
        } catch (e: Exception) {
            if (e is kotlinx.coroutines.CancellationException) throw e
            _message.value = "Couldn't save the song: ${e.message ?: e.javaClass.simpleName}"
        } finally {
            _busy.value = null
        }
    }

    fun saveSoundCloud(link: String) = songJob { progress -> listOf(SongSaver.fromSoundCloud(ctx, link, progress)) }

    fun saveFiles(uris: List<Uri>) = songJob { progress ->
        val names = mutableListOf<String>()
        uris.forEachIndexed { i, u ->
            names += SongSaver.fromFile(ctx, u) { p -> progress(if (uris.size > 1) "(${i + 1}/${uris.size}) $p" else p) }
        }
        names
    }

    /** The newest cbmm release that has an Android build. */
    fun newestCbmm(): Release? =
        newest(_releases.value.filter { it.assets.containsKey(ModInstaller.ASSET) }, "cbmm")
    fun newestApp(): Release? = newest(_releases.value, "android")

    fun cbmmUpdate(): Boolean {
        val installed = _mod.value.installed ?: return false
        val latest = newestCbmm() ?: return false
        return compareVersions(versionOf(latest.tag), installed) > 0
    }

    fun appUpdate(): Boolean = newestApp()?.let { compareVersions(versionOf(it.tag), appVersion) > 0 } ?: false

    /** Releases from GitHub: at most once an hour unless [force] (the Check for updates button). */
    fun refresh(force: Boolean) = viewModelScope.launch {
        if (force && _creatorsFailed.value) loadCreators()
        val p = ctx.store.data.first()
        val last = p[K_CHECKED] ?: 0L
        if (!force && System.currentTimeMillis() - last < HOUR_MS && _releases.value.isNotEmpty()) return@launch
        if (force) _busy.value = "Checking for updates..."
        try {
            val text = Downloader.text(RELEASES_URL)
            _releases.value = parseReleases(text)
            ctx.store.edit { it[K_RELEASES] = text; it[K_CHECKED] = System.currentTimeMillis() }
            _offline.value = false
            if (force) {
                _message.value = when {
                    appUpdate() || cbmmUpdate() -> "Updates are available"
                    else -> "Everything is up to date"
                }
            }
        } catch (e: Exception) {
            _offline.value = true
            if (force) _message.value = "Couldn't reach GitHub"
        } finally {
            if (force) _busy.value = null
            refreshMod()
        }
    }

    private fun loadCreators() = viewModelScope.launch {
        try {
            val text = Downloader.text(CREATORS_URL)
            parseCreators(text).onSuccess { list ->
                _creators.value = list
                _creatorsFailed.value = false
                ctx.store.edit { it[K_CREATORS] = text }
            }.onFailure { if (_creators.value.isEmpty()) _creatorsFailed.value = true }
        } catch (_: Exception) {
            // Cached profiles (if any) stay on screen.
            if (_creators.value.isEmpty()) _creatorsFailed.value = true
        }
    }

    fun refreshMod() = viewModelScope.launch {
        val state = withContext(Dispatchers.IO) {
            val dir = SafModsDir(ctx, tree)
            ModState(
                geodeInstalled = GeodeFolder.geodeInstalled(ctx),
                folderGranted = dir.exists(),
                installed = runCatching { ModInstaller(dir, Downloader::bytes).installedVersion() }.getOrNull(),
            )
        }
        _mod.value = state
    }

    fun folderPicked(uri: Uri) = viewModelScope.launch {
        runCatching { GeodeFolder.remember(ctx, uri) }
        tree = uri
        ctx.store.edit { it[K_TREE] = uri.toString() }
        refreshMod().join()
        if (!_mod.value.folderGranted) _message.value = "That isn't Geode's mods folder. Pick Android/media/com.geode.launcher."
    }

    private suspend fun sums(release: Release): Map<String, String> =
        release.assets["SHA256SUMS"]?.let { parseSha256Sums(Downloader.text(it)) } ?: emptyMap()

    fun installCbmm() = viewModelScope.launch {
        val release = newestCbmm() ?: run { _message.value = "No Android build of cbmm is released yet"; return@launch }
        _busy.value = "Installing cbmm ${versionOf(release.tag)}..."
        val result = try {
            withContext(Dispatchers.IO) { ModInstaller(SafModsDir(ctx, tree), Downloader::bytes).install(release, sums(release)) }
        } catch (e: Exception) {
            InstallResult.Failed("Couldn't reach GitHub")
        }
        _busy.value = null
        _message.value = when (result) {
            InstallResult.Ok -> "cbmm ${versionOf(release.tag)} installed. Restart Geometry Dash."
            InstallResult.NoFolder -> "Choose Geode's folder first"
            InstallResult.ChecksumMismatch -> "The download didn't match its checksum, so nothing was installed"
            is InstallResult.Failed -> result.message
        }
        refreshMod()
    }

    fun removeCbmm() = viewModelScope.launch {
        val ok = withContext(Dispatchers.IO) { ModInstaller(SafModsDir(ctx, tree), Downloader::bytes).remove() }
        _message.value = if (ok) "cbmm removed. Restart Geometry Dash." else "cbmm isn't installed"
        refreshMod()
    }

    fun updateApp(activity: Context) = installApk(activity, io.github.catdesufr.catberry.install.SELF)

    /** The newest release of a phone app (ac-android-v..., mtools-android-v...). */
    fun newestOf(app: io.github.catdesufr.catberry.install.PhoneApp): Release? = newest(_releases.value, app.tagPrefix)

    /** Bumped after returning to the app, so installed versions are read again. */
    private val _installedTick = MutableStateFlow(0)
    val installedTick: StateFlow<Int> = _installedTick
    fun recheckInstalled() { _installedTick.value++ }

    fun installApk(activity: Context, app: io.github.catdesufr.catberry.install.PhoneApp) = viewModelScope.launch {
        val release = newestOf(app) ?: run { _message.value = "No release of ${app.name} for Android yet"; return@launch }
        _busy.value = "Downloading ${app.name} ${versionOf(release.tag)}..."
        val result = try {
            SelfUpdater.update(activity, release, sums(release), app.asset)
        } catch (e: Exception) {
            SelfUpdater.Result.Failed("Couldn't reach GitHub")
        }
        _busy.value = null
        when (result) {
            SelfUpdater.Result.Started -> Unit
            SelfUpdater.Result.NeedsPermission -> {
                _message.value = "Allow catberry to install apps, then tap Update again"
                activity.startActivity(SelfUpdater.permissionIntent(activity))
            }
            SelfUpdater.Result.ChecksumMismatch -> _message.value = "The download didn't match its checksum"
            is SelfUpdater.Result.Failed -> _message.value = result.message
        }
    }
}
