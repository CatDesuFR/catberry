package io.github.catdesufr.catberry.ui

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.VolumeOff
import androidx.compose.material.icons.automirrored.filled.VolumeUp
import androidx.compose.material3.FilledIconButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.media3.common.AudioAttributes
import androidx.media3.common.C
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.media3.common.MediaItem
import androidx.media3.common.Player
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.ui.AspectRatioFrameLayout
import androidx.media3.ui.PlayerView
import coil.compose.AsyncImage
import io.github.catdesufr.catberry.data.Creator

@Composable
fun CreatorsScreen(state: AppState) {
    val creators by state.creators.collectAsState()
    val failed by state.creatorsFailed.collectAsState()
    var open by rememberSaveable { mutableStateOf<String?>(null) }
    var muted by rememberSaveable { mutableStateOf(false) }
    val selected = creators.firstOrNull { it.name == open }
    // The open profile's song, else the first creator's: one plays while this tab is open.
    val songOf = selected?.takeIf { it.song != null } ?: creators.firstOrNull { it.song != null }
    songOf?.song?.let { CreatorSong(it, muted) }
    if (selected != null) {
        BackHandler { open = null }
        ProfileScreen(selected, muted, onMute = { muted = !muted }) { open = null }
        return
    }
    LazyColumn(contentPadding = PaddingValues(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        item { OfflineBanner(state) }
        item { Text("Creators", style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold) }
        songOf?.let { c -> item { SongRow(c.songTitle, muted) { muted = !muted } } }
        if (creators.isEmpty()) item {
            Text(if (failed) "Couldn't reach GitHub. Tap Check for updates on the Dashboard to try again." else "Loading profiles...", color = Color.Gray)
        }
        items(creators, key = { it.name }) { c -> CreatorCard(c) { open = c.name } }
    }
}

@Composable
private fun CreatorCard(c: Creator, onClick: () -> Unit) {
    Box(Modifier.fillMaxWidth().height(140.dp).clip(RoundedCornerShape(18.dp)).clickable(onClick = onClick)) {
        Wallpaper(c.wallpaper, video = false)
        Box(Modifier.fillMaxSize().background(Brush.horizontalGradient(listOf(Color(0xDD141120), Color(0x55141120)))))
        Row(Modifier.fillMaxSize().padding(16.dp), verticalAlignment = Alignment.CenterVertically) {
            Avatar(c.avatar, 72)
            Spacer(Modifier.width(14.dp))
            Column {
                Text(c.name, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold, color = Color.White)
                if (c.handle.isNotEmpty()) Text("@${c.handle}", color = Color(0xFFCCC2E8), style = MaterialTheme.typography.bodySmall)
                if (c.bio.isNotEmpty()) Text(c.bio, color = Color(0xFFE6E0F5), maxLines = 2, style = MaterialTheme.typography.bodySmall)
            }
        }
    }
}

/** guns.lol style: the wallpaper fills the screen, a glassy card in the middle. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun ProfileScreen(c: Creator, muted: Boolean, onMute: () -> Unit, onBack: () -> Unit) {
    val ctx = LocalContext.current
    Box(Modifier.fillMaxSize()) {
        Wallpaper(c.wallpaper, video = true)
        Box(Modifier.fillMaxSize().background(Color(0x66000000)))
        IconButton(onClick = onBack, Modifier.padding(8.dp)) {
            Icon(Icons.AutoMirrored.Filled.ArrowBack, contentDescription = "Back", tint = Color.White)
        }
        Column(
            Modifier.align(Alignment.Center).padding(24.dp).fillMaxWidth()
                .clip(RoundedCornerShape(24.dp)).background(Color(0x99141120))
                .border(1.dp, Color(0x44B98CFF), RoundedCornerShape(24.dp)).padding(24.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            Avatar(c.avatar, 112)
            Text(c.name, style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold, color = Color.White)
            if (c.handle.isNotEmpty()) Text("@${c.handle}", color = Color(0xFFCCC2E8))
            if (c.bio.isNotEmpty()) Text(c.bio, color = Color(0xFFE6E0F5), textAlign = TextAlign.Center)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.CenterHorizontally)) {
                c.links.forEach { l -> OutlinedButton(onClick = { ctx.open(l.url) }) { Text(l.label, color = Color.White) } }
            }
            if (c.song != null) SongRow(c.songTitle, muted, onMute)
        }
    }
}

@Composable
private fun Avatar(url: String?, sizeDp: Int) {
    AsyncImage(
        model = url,
        contentDescription = null,
        contentScale = ContentScale.Crop,
        modifier = Modifier.size(sizeDp.dp).clip(CircleShape).border(2.dp, Berry, CircleShape).background(Card),
    )
}

/** An image, or for an .mp4 a muted looping video (only on the profile; cards show nothing for videos). */
@Composable
private fun Wallpaper(url: String?, video: Boolean) {
    if (url == null) {
        Box(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Color(0xFF2A2540), Night))))
        return
    }
    if (url.endsWith(".mp4", ignoreCase = true)) {
        if (video) VideoWallpaper(url)
        else Box(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(Color(0xFF2A2540), Night))))
        return
    }
    AsyncImage(model = url, contentDescription = null, contentScale = ContentScale.Crop, modifier = Modifier.fillMaxSize())
}

@androidx.annotation.OptIn(androidx.media3.common.util.UnstableApi::class)
@Composable
private fun VideoWallpaper(url: String) {
    val ctx = LocalContext.current
    val player = remember(url) {
        ExoPlayer.Builder(ctx).build().apply {
            setMediaItem(MediaItem.fromUri(url))
            volume = 0f
            repeatMode = Player.REPEAT_MODE_ALL
            playWhenReady = true
            prepare()
        }
    }
    PauseInBackground(player, resume = true)
    DisposableEffect(player) { onDispose { player.release() } }
    AndroidView(
        factory = {
            PlayerView(it).apply {
                useController = false
                resizeMode = AspectRatioFrameLayout.RESIZE_MODE_ZOOM
                this.player = player
            }
        },
        modifier = Modifier.fillMaxSize(),
    )
}

/**
 * The creator's song: plays by itself and loops while the Creators tab is on
 * screen; stops when the tab closes (this leaves composition) and pauses while
 * the app is in the background.
 */
@Composable
private fun CreatorSong(url: String, muted: Boolean) {
    val ctx = LocalContext.current
    val player = remember(url) {
        ExoPlayer.Builder(ctx)
            .setAudioAttributes(AudioAttributes.Builder().setUsage(C.USAGE_MEDIA).setContentType(C.AUDIO_CONTENT_TYPE_MUSIC).build(), true)
            .build().apply {
            setMediaItem(MediaItem.fromUri(url))
            repeatMode = Player.REPEAT_MODE_ALL
            playWhenReady = true
            prepare()
        }
    }
    LaunchedEffect(player, muted) { player.volume = if (muted) 0f else 1f }
    PauseInBackground(player, resume = true)
    DisposableEffect(player) { onDispose { player.release() } }
}

/** Mute switch and the song's title. */
@Composable
private fun SongRow(title: String, muted: Boolean, onMute: () -> Unit) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        FilledIconButton(onClick = onMute) {
            Icon(if (muted) Icons.AutoMirrored.Filled.VolumeOff else Icons.AutoMirrored.Filled.VolumeUp,
                contentDescription = if (muted) "Unmute" else "Mute")
        }
        Spacer(Modifier.width(10.dp))
        Text((if (muted) "Muted: " else "Playing: ") + title.ifEmpty { "Song" }, color = Color.White)
    }
}

/** Pauses [player] when the app leaves the screen; [resume] restarts it on return (the muted wallpaper). */
@Composable
private fun PauseInBackground(player: Player, resume: Boolean) {
    val owner = LocalLifecycleOwner.current
    DisposableEffect(owner, player) {
        val obs = LifecycleEventObserver { _, e ->
            when (e) {
                Lifecycle.Event.ON_STOP -> player.pause()
                Lifecycle.Event.ON_START -> if (resume) player.play()
                else -> Unit
            }
        }
        owner.lifecycle.addObserver(obs)
        onDispose { owner.lifecycle.removeObserver(obs) }
    }
}
