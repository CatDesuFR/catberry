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
import androidx.compose.material.icons.filled.Pause
import androidx.compose.material.icons.filled.PlayArrow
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
    val selected = creators.firstOrNull { it.name == open }
    if (selected != null) {
        BackHandler { open = null }
        ProfileScreen(selected) { open = null }
        return
    }
    LazyColumn(contentPadding = PaddingValues(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        item { OfflineBanner(state) }
        item { Text("Creators", style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold) }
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
@Composable
fun ProfileScreen(c: Creator, onBack: () -> Unit) {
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
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                c.links.forEach { l -> OutlinedButton(onClick = { ctx.open(l.url) }) { Text(l.label, color = Color.White) } }
            }
            c.song?.let { SongButton(it, c.songTitle) }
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

/** Plays only when tapped; stops when the profile closes. */
@Composable
private fun SongButton(url: String, title: String) {
    val ctx = LocalContext.current
    var playing by remember { mutableStateOf(false) }
    val player = remember(url) {
        ExoPlayer.Builder(ctx)
            .setAudioAttributes(AudioAttributes.Builder().setUsage(C.USAGE_MEDIA).setContentType(C.AUDIO_CONTENT_TYPE_MUSIC).build(), true)
            .build().apply {
            setMediaItem(MediaItem.fromUri(url))
            repeatMode = Player.REPEAT_MODE_ALL
            playWhenReady = false
            prepare()
        }
    }
    PauseInBackground(player, resume = false)
    // Audio focus loss (a call, another app) pauses the player: keep the button in step.
    DisposableEffect(player) {
        val l = object : Player.Listener {
            override fun onIsPlayingChanged(isPlaying: Boolean) { if (!isPlaying && !player.playWhenReady) playing = false }
        }
        player.addListener(l)
        onDispose { player.removeListener(l); player.release() }
    }
    Row(verticalAlignment = Alignment.CenterVertically) {
        FilledIconButton(onClick = {
            playing = !playing
            if (playing) player.play() else player.pause()
        }) {
            Icon(if (playing) Icons.Filled.Pause else Icons.Filled.PlayArrow, contentDescription = if (playing) "Pause" else "Play")
        }
        if (title.isNotEmpty()) {
            Spacer(Modifier.width(10.dp))
            Text(title, color = Color.White)
        }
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
