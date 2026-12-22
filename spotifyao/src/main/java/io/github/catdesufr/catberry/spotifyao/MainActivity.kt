package io.github.catdesufr.catberry.spotifyao

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.net.Uri
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.IntentSenderRequest
import androidx.activity.result.PickVisualMediaRequest
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Download
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.LibraryMusic
import androidx.compose.material.icons.filled.MusicNote
import androidx.compose.material.icons.filled.Pause
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import androidx.media3.common.MediaItem
import androidx.media3.common.Player
import androidx.media3.exoplayer.ExoPlayer
import io.github.catdesufr.catberry.touch.CatTheme
import io.github.catdesufr.catberry.touch.Section
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.launch

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        takeShare(intent)
        enableEdgeToEdge()
        setContent { CatTheme { SpotifyaoApp() } }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        takeShare(intent)
    }

    private fun takeShare(intent: Intent?) {
        if (intent?.action != Intent.ACTION_SEND) return
        intent.getStringExtra(Intent.EXTRA_TEXT)?.let { shared.value = it }
        intent.action = null
    }

    companion object {
        /** Text shared from another app (a SoundCloud link), waiting to be saved. */
        val shared = MutableStateFlow<String?>(null)
    }
}

private enum class Tab(val label: String) { Save("Save"), Library("Library"), About("About") }

@Composable
private fun SpotifyaoApp() {
    val ctx = LocalContext.current
    val prefs = remember { ctx.getSharedPreferences("spotifyao", Context.MODE_PRIVATE) }
    var tab by rememberSaveable { mutableStateOf(Tab.Save) }
    var busy by remember { mutableStateOf<String?>(null) }
    var noticeSeen by remember { mutableStateOf(prefs.getBoolean("notice", false)) }
    var libraryTick by remember { mutableStateOf(0) }
    val snackbar = remember { SnackbarHostState() }
    val scope = rememberCoroutineScope()

    fun say(text: String) { scope.launch { snackbar.showSnackbar(text) } }

    /** Runs one saving job; the progress line shows while it works. */
    fun job(work: suspend ((String) -> Unit) -> List<String>) {
        if (busy != null) { say("Wait for the current song to finish."); return }
        scope.launch {
            busy = "Starting..."
            try {
                val names = work { busy = it }
                libraryTick++
                say(if (names.size == 1) "Saved ${names[0]}" else "Saved ${names.size} songs")
            } catch (e: CancellationException) {
                throw e
            } catch (e: SongError) {
                say(e.message ?: "Couldn't save it")
            } catch (e: Exception) {
                say("Couldn't save the song: ${e.message ?: e.javaClass.simpleName}")
            } finally {
                busy = null
            }
        }
    }

    val saveLink: (String) -> Unit = { link -> job { p -> listOf(SongSaver.fromSoundCloud(ctx, link, p)) } }
    val saveFiles: (List<Uri>) -> Unit = { uris ->
        job { p ->
            uris.mapIndexed { i, u -> SongSaver.fromFile(ctx, u) { m -> p(if (uris.size > 1) "(${i + 1}/${uris.size}) $m" else m) } }
        }
    }

    val shared by MainActivity.shared.collectAsState()
    LaunchedEffect(shared, noticeSeen) {
        val text = shared ?: return@LaunchedEffect
        if (!noticeSeen) return@LaunchedEffect  // saved once the notice is read
        MainActivity.shared.value = null
        tab = Tab.Save
        saveLink(linkInSharedText(text) ?: text)
    }

    if (!noticeSeen) {
        AlertDialog(
            onDismissRequest = {},
            title = { Text("Before You Save Songs") },
            text = {
                Text(
                    "spotifyao keeps songs on this phone only, for you to listen to. Only save songs you're allowed " +
                        "to: your own, ones the artist offers as a free download, or where personal copies are allowed " +
                        "where you live. When an artist has turned on SoundCloud's download, spotifyao uses it.\n\n" +
                        "spotifyao isn't made by Spotify or SoundCloud.",
                )
            },
            confirmButton = {
                Button(onClick = { prefs.edit().putBoolean("notice", true).apply(); noticeSeen = true }) { Text("Got It") }
            },
        )
    }

    Scaffold(
        snackbarHost = { SnackbarHost(snackbar) },
        bottomBar = {
            NavigationBar {
                Tab.entries.forEach { t ->
                    NavigationBarItem(
                        selected = tab == t,
                        onClick = { tab = t },
                        icon = {
                            Icon(
                                when (t) {
                                    Tab.Save -> Icons.Filled.Download
                                    Tab.Library -> Icons.Filled.LibraryMusic
                                    Tab.About -> Icons.Filled.Info
                                },
                                contentDescription = null,
                            )
                        },
                        label = { Text(t.label) },
                    )
                }
            }
        },
    ) { inner ->
        Column(Modifier.fillMaxSize().background(MaterialTheme.colorScheme.background).padding(inner)) {
            busy?.let {
                LinearProgressIndicator(Modifier.fillMaxWidth())
                Text(it, Modifier.padding(horizontal = 16.dp, vertical = 4.dp), color = Color.White)
            }
            when (tab) {
                Tab.Save -> SaveScreen(busy == null, saveLink, saveFiles, ::say)
                Tab.Library -> LibraryScreen(libraryTick, ::say)
                Tab.About -> AboutScreen()
            }
        }
    }
}

// ------------------------------------------------------------ Save

@Composable
private fun SaveScreen(idle: Boolean, saveLink: (String) -> Unit, saveFiles: (List<Uri>) -> Unit, say: (String) -> Unit) {
    val ctx = LocalContext.current
    var link by rememberSaveable { mutableStateOf("") }
    val files = rememberLauncherForActivityResult(ActivityResultContracts.OpenMultipleDocuments()) { if (it.isNotEmpty()) saveFiles(it) }
    // Android 9 and older: writing to Music needs the storage permission.
    var pending by remember { mutableStateOf<(() -> Unit)?>(null) }
    val permission = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { ok ->
        if (ok) pending?.invoke() else say("spotifyao needs storage access to save songs to Music.")
        pending = null
    }
    fun withStorage(action: () -> Unit) {
        val granted = Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q ||
            ContextCompat.checkSelfPermission(ctx, Manifest.permission.WRITE_EXTERNAL_STORAGE) == PackageManager.PERMISSION_GRANTED
        if (granted) action() else { pending = action; permission.launch(Manifest.permission.WRITE_EXTERNAL_STORAGE) }
    }
    LazyColumn(contentPadding = PaddingValues(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        item {
            Text("spotifyao", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold, color = Color.White)
            Text("Songs for Spotify: saved as MP3s with title, artist and cover in Music/${SongSaver.FOLDER}.", color = Color.Gray)
        }
        item {
            Section("From SoundCloud") {
                OutlinedTextField(
                    value = link, onValueChange = { link = it }, label = { Text("SoundCloud link") },
                    singleLine = true, modifier = Modifier.fillMaxWidth(),
                )
                Button(onClick = { withStorage { saveLink(link.trim()); link = "" } }, enabled = idle && link.isNotBlank()) { Text("Save Song") }
                Text("Or in the SoundCloud app: Share on a song, then spotifyao.", color = Color.Gray, style = MaterialTheme.typography.bodySmall)
            }
        }
        item {
            Section("From Your Files") {
                Text("MP3s are copied as they are; other audio is converted to MP3.", style = MaterialTheme.typography.bodySmall, color = Color.Gray)
                OutlinedButton(onClick = { withStorage { files.launch(arrayOf("audio/*")) } }, enabled = idle) { Text("Add Audio Files") }
            }
        }
        item {
            Section("Play Them In Spotify") {
                Text(
                    "In Spotify: Settings → turn on \"Show audio files from this device\". The songs show up in " +
                        "Your Library → Local Files, and you can add them to playlists from there. Changes you make " +
                        "in Library (title, artist, cover) show in Spotify too.",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
        }
    }
}

// ------------------------------------------------------------ Library

@Composable
private fun LibraryScreen(tick: Int, say: (String) -> Unit) {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()
    var songs by remember { mutableStateOf<List<Song>?>(null) }
    var reload by remember { mutableStateOf(0) }
    var editing by remember { mutableStateOf<Song?>(null) }
    var deleting by remember { mutableStateOf<Song?>(null) }
    var retry by remember { mutableStateOf<(suspend () -> Unit)?>(null) }
    var playing by remember { mutableStateOf<Uri?>(null) }

    val readPermission = if (Build.VERSION.SDK_INT >= 33) Manifest.permission.READ_MEDIA_AUDIO else Manifest.permission.READ_EXTERNAL_STORAGE
    var canRead by remember { mutableStateOf(ContextCompat.checkSelfPermission(ctx, readPermission) == PackageManager.PERMISSION_GRANTED) }
    val askRead = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { canRead = it; reload++ }

    // Android's "allow spotifyao to change this file?" for songs an earlier install saved.
    val allow = rememberLauncherForActivityResult(ActivityResultContracts.StartIntentSenderForResult()) { r ->
        val again = retry
        retry = null
        if (r.resultCode == android.app.Activity.RESULT_OK && again != null) scope.launch {
            runCatching { again() }.onFailure { say("Couldn't change it: ${it.message}") }
            reload++
        }
    }
    fun change(work: suspend () -> Unit) = scope.launch {
        try {
            work()
            reload++
        } catch (e: NeedsPermission) {
            retry = work
            allow.launch(IntentSenderRequest.Builder(e.sender).build())
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            say("Couldn't change it: ${e.message ?: e.javaClass.simpleName}")
        }
    }

    LaunchedEffect(tick, reload, canRead) { songs = Library.list(ctx) }

    val player = remember {
        ExoPlayer.Builder(ctx).build().apply {
            addListener(object : Player.Listener {
                override fun onPlaybackStateChanged(state: Int) { if (state == Player.STATE_ENDED) playing = null }
            })
        }
    }
    DisposableEffect(player) { onDispose { player.release() } }
    fun toggle(s: Song) {
        if (playing == s.uri) { player.pause(); playing = null; return }
        player.setMediaItem(MediaItem.fromUri(s.uri))
        player.prepare()
        player.play()
        playing = s.uri
    }

    LazyColumn(contentPadding = PaddingValues(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        item { Text("Library", style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold, color = Color.White) }
        if (!canRead) item {
            Section("Songs From Before") {
                Text(
                    "To also show songs saved before spotifyao was (re)installed, it needs to see your music files.",
                    style = MaterialTheme.typography.bodySmall,
                )
                OutlinedButton(onClick = { askRead.launch(readPermission) }) { Text("Allow") }
            }
        }
        val list = songs
        when {
            list == null -> item { Text("Loading...", color = Color.Gray) }
            list.isEmpty() -> item { Text("No songs yet. Save some in the Save tab.", color = Color.Gray) }
            else -> items(list, key = { it.uri.toString() }) { s ->
                SongRow(s, playing == s.uri, tick + reload, onPlay = { toggle(s) }, onEdit = { editing = s }, onDelete = { deleting = s })
            }
        }
    }

    editing?.let { s ->
        EditDialog(s, onDismiss = { editing = null }) { title, artist, cover ->
            editing = null
            if (playing == s.uri) { player.stop(); playing = null }
            change { Library.retag(ctx, s, title, artist, cover) }
        }
    }
    deleting?.let { s ->
        AlertDialog(
            onDismissRequest = { deleting = null },
            title = { Text("Delete This Song?") },
            text = { Text("${s.name} will be removed from this phone.") },
            confirmButton = {
                TextButton(onClick = {
                    deleting = null
                    if (playing == s.uri) { player.stop(); playing = null }
                    change { Library.delete(ctx, s) }
                }) { Text("Delete") }
            },
            dismissButton = { TextButton(onClick = { deleting = null }) { Text("Cancel") } },
        )
    }
}

@Composable
private fun SongRow(s: Song, playing: Boolean, version: Int, onPlay: () -> Unit, onEdit: () -> Unit, onDelete: () -> Unit) {
    val ctx = LocalContext.current
    var cover by remember(s.uri, version) { mutableStateOf<Bitmap?>(null) }
    LaunchedEffect(s.uri, version) { cover = Library.cover(ctx, s.uri) }
    Row(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp)).background(MaterialTheme.colorScheme.surface).clickable(onClick = onEdit).padding(8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(48.dp).clip(RoundedCornerShape(6.dp)).background(Color(0xFF2A2540)), contentAlignment = Alignment.Center) {
            val c = cover
            if (c != null) Image(c.asImageBitmap(), null, Modifier.fillMaxSize(), contentScale = ContentScale.Crop)
            else Icon(Icons.Filled.MusicNote, null, tint = Color.Gray)
        }
        Spacer(Modifier.width(12.dp))
        Column(Modifier.weight(1f)) {
            Text(s.title.ifEmpty { s.name }, color = Color.White, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(s.artist.ifEmpty { "Unknown artist" }, color = Color.Gray, style = MaterialTheme.typography.bodySmall, maxLines = 1)
        }
        IconButton(onClick = onPlay) { Icon(if (playing) Icons.Filled.Pause else Icons.Filled.PlayArrow, if (playing) "Pause" else "Play") }
        TextButton(onClick = onDelete) { Text("Delete") }
    }
}

@Composable
private fun EditDialog(s: Song, onDismiss: () -> Unit, onSave: (String, String, ByteArray?) -> Unit) {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()
    var title by remember { mutableStateOf(s.title.ifEmpty { s.name.removeSuffix(".mp3") }) }
    var artist by remember { mutableStateOf(s.artist) }
    var cover by remember { mutableStateOf<ByteArray?>(null) }
    var preview by remember { mutableStateOf<Bitmap?>(null) }
    LaunchedEffect(s.uri) { preview = Library.cover(ctx, s.uri, 400) }
    val pick = rememberLauncherForActivityResult(ActivityResultContracts.PickVisualMedia()) { uri ->
        if (uri != null) scope.launch {
            runCatching { Library.coverFromImage(ctx, uri) }.onSuccess { jpeg ->
                cover = jpeg
                preview = android.graphics.BitmapFactory.decodeByteArray(jpeg, 0, jpeg.size)
            }
        }
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Edit Song") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.size(72.dp).clip(RoundedCornerShape(8.dp)).background(Color(0xFF2A2540)), contentAlignment = Alignment.Center) {
                        val p = preview
                        if (p != null) Image(p.asImageBitmap(), null, Modifier.fillMaxSize(), contentScale = ContentScale.Crop)
                        else Icon(Icons.Filled.MusicNote, null, tint = Color.Gray)
                    }
                    Spacer(Modifier.width(12.dp))
                    OutlinedButton(onClick = { pick.launch(PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly)) }) { Text("Change Cover") }
                }
                OutlinedTextField(title, { title = it }, label = { Text("Title") }, singleLine = true)
                OutlinedTextField(artist, { artist = it }, label = { Text("Artist") }, singleLine = true)
            }
        },
        confirmButton = { Button(onClick = { onSave(title.trim(), artist.trim(), cover) }, enabled = title.isNotBlank()) { Text("Save") } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

// ------------------------------------------------------------ About

private data class License(val name: String, val license: String, val url: String)

private val licenses = listOf(
    License("jump3r (MP3 encoder, a Java port of LAME)", "GNU LGPL 2.1 or later. Its unmodified source: github.com/Sciss/jump3r", "https://github.com/Sciss/jump3r"),
    License("AndroidX, Jetpack Compose, Media3", "Apache License 2.0", "https://www.apache.org/licenses/LICENSE-2.0"),
    License("OkHttp", "Apache License 2.0", "https://github.com/square/okhttp"),
    License("kotlinx.serialization, kotlinx.coroutines", "Apache License 2.0", "https://github.com/Kotlin/kotlinx.serialization"),
)

@Composable
private fun AboutScreen() {
    val ctx = LocalContext.current
    val version = remember { runCatching { ctx.packageManager.getPackageInfo(ctx.packageName, 0).versionName }.getOrNull() ?: "" }
    fun open(url: String) = ctx.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
    LazyColumn(contentPadding = PaddingValues(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        item {
            Text("spotifyao $version", style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold, color = Color.White)
            Text("Part of catberry, by CatDesu.", color = Color.Gray)
        }
        item {
            Section("Good To Know") {
                Text(
                    "spotifyao isn't made by, or connected to, Spotify or SoundCloud. Spotify is a trademark of " +
                        "Spotify AB; SoundCloud is a trademark of SoundCloud Global Limited & Co. KG.\n\n" +
                        "Songs stay on this phone; spotifyao uploads and shares nothing. Only save songs you're " +
                        "allowed to keep.",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
        }
        item {
            Section("Licenses") {
                licenses.forEach { l ->
                    Column(Modifier.fillMaxWidth().clickable { open(l.url) }.padding(vertical = 4.dp)) {
                        Text(l.name, color = Color.White)
                        Text(l.license, color = Color.Gray, style = MaterialTheme.typography.bodySmall)
                    }
                }
                Text(
                    "jump3r is used unchanged, as its own library inside the app; under the LGPL you may replace it with your own build.",
                    color = Color.Gray, style = MaterialTheme.typography.bodySmall,
                )
            }
        }
    }
}
