package io.github.catdesufr.catberry.ui

import android.content.Context
import android.content.Intent
import android.net.Uri
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.material3.OutlinedTextField
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import io.github.catdesufr.catberry.data.versionOf

fun Context.open(url: String) = startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)))

@Composable
fun Section(title: String, content: @Composable () -> Unit) {
    Card(
        Modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface),
        shape = RoundedCornerShape(16.dp),
    ) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(title, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
            content()
        }
    }
}

@Composable
fun Badge(text: String, color: Color) {
    Text(
        text,
        Modifier.background(color.copy(alpha = 0.2f), RoundedCornerShape(6.dp)).padding(horizontal = 8.dp, vertical = 2.dp),
        color = color,
        style = MaterialTheme.typography.labelSmall,
    )
}

@Composable
fun OfflineBanner(state: AppState) {
    val offline by state.offline.collectAsState()
    if (offline) {
        Text(
            "Couldn't reach GitHub. Showing what was saved last time.",
            Modifier.fillMaxWidth().background(Color(0x33FF8A65), RoundedCornerShape(12.dp)).padding(12.dp),
            color = Color(0xFFFFAB91),
            style = MaterialTheme.typography.bodySmall,
        )
    }
}

// ---------------------------------------------------------------- Dashboard

@Composable
fun DashboardScreen(state: AppState) {
    val ctx = LocalContext.current
    val mod by state.mod.collectAsState()
    val releases by state.releases.collectAsState()
    val busy by state.busy.collectAsState()
    val cbmm = remember(releases) { state.newestCbmm() }
    val app = remember(releases) { state.newestApp() }
    LazyColumn(contentPadding = androidx.compose.foundation.layout.PaddingValues(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        item {
            Text("catberry", style = MaterialTheme.typography.headlineMedium, color = Berry, fontWeight = FontWeight.Bold)
            Text("version ${state.appVersion}", style = MaterialTheme.typography.bodySmall, color = Color.Gray)
        }
        item { OfflineBanner(state) }
        item {
            Section("Status") {
                StatusRow("Geode launcher", if (mod.geodeInstalled) "installed" else "not installed", mod.geodeInstalled)
                StatusRow("Geode's folder", if (mod.folderGranted) "allowed" else "not chosen yet", mod.folderGranted)
                StatusRow("cbmm", mod.installed?.let { "installed ($it)" } ?: "not installed", mod.installed != null)
                if (!mod.geodeInstalled) {
                    OutlinedButton(onClick = { ctx.open("https://geode-sdk.org/install") }) { Text("Get Geode") }
                }
            }
        }
        item {
            Section("Updates") {
                UpdateRow("cbmm", mod.installed, cbmm?.let { versionOf(it.tag) }, state.cbmmUpdate(), busy == null) { state.installCbmm() }
                UpdateRow("catberry app", state.appVersion, app?.let { versionOf(it.tag) }, state.appUpdate(), busy == null) { state.updateApp(ctx) }
                Button(onClick = { state.refresh(force = true) }, enabled = busy == null) { Text("Check for updates") }
            }
        }
        item { Text("Latest releases", style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold) }
        items(releases.sortedByDescending { it.publishedAt }.take(8), key = { it.tag }) { r ->
            Row(
                Modifier.fillMaxWidth().clickable { ctx.open(r.url) }.padding(vertical = 6.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(r.name, Modifier.weight(1f))
                Text(r.publishedAt.take(10), color = Color.Gray, style = MaterialTheme.typography.bodySmall)
            }
        }
    }
}

@Composable
private fun StatusRow(label: String, value: String, good: Boolean) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(label, Modifier.weight(1f))
        Badge(value, if (good) Leaf else Color(0xFFFFB74D))
    }
}

@Composable
private fun UpdateRow(name: String, have: String?, latest: String?, update: Boolean, enabled: Boolean, onUpdate: () -> Unit) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) {
            Text(name)
            Text(
                when {
                    latest == null -> "no release found"
                    have == null -> "newest: $latest"
                    update -> "$have → $latest"
                    else -> "up to date ($have)"
                },
                color = Color.Gray, style = MaterialTheme.typography.bodySmall,
            )
        }
        if (update) Button(onClick = onUpdate, enabled = enabled) { Text("Update") }
    }
}

// ---------------------------------------------------------------- Tools

private data class PcTool(val id: String, val name: String, val what: String)

private val pcTools = listOf(
    PcTool("vskm", "vskm", "Vencord plugins for Vesktop."),
    PcTool("roof-carton-engine", "roofce", "Wallpaper manager for Linux on Wayland: live videos and more."),
    PcTool("scan", "scan", "PC check for cheats (Windows)."),
)

@Composable
fun ToolsScreen(state: AppState, pickFolder: () -> Unit) {
    val ctx = LocalContext.current
    val mod by state.mod.collectAsState()
    val busy by state.busy.collectAsState()
    // Read so this screen redraws when releases arrive (newestCbmm/cbmmUpdate derive from them).
    val releases by state.releases.collectAsState()
    val cbmm = remember(releases) { state.newestCbmm() }
    LazyColumn(contentPadding = androidx.compose.foundation.layout.PaddingValues(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        item { OfflineBanner(state) }
        item {
            Section("cbmm  ·  Catberry's Mod Menu") {
                Text("A mod menu for Geometry Dash 2.2074 (Geode). Tap the round cbmm button in game to open it.",
                    style = MaterialTheme.typography.bodyMedium)
                Text(
                    "Installed: ${mod.installed ?: "no"}   ·   Newest: ${cbmm?.let { versionOf(it.tag) } ?: "none yet"}",
                    color = Color.Gray, style = MaterialTheme.typography.bodySmall,
                )
                if (!mod.folderGranted) {
                    Text(
                        "catberry needs access to Geode's folder once. In the picker, open Android → media → " +
                            "com.geode.launcher and tap \"Use this folder\".",
                        style = MaterialTheme.typography.bodySmall,
                    )
                    Button(onClick = pickFolder, enabled = mod.geodeInstalled) { Text("Choose Geode's folder") }
                    if (!mod.geodeInstalled) Text("Install the Geode launcher first.", color = Color(0xFFFFB74D))
                } else {
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        when {
                            mod.installed == null -> Button(onClick = { state.installCbmm() }, enabled = busy == null && cbmm != null) { Text("Install") }
                            state.cbmmUpdate() -> Button(onClick = { state.installCbmm() }, enabled = busy == null) { Text("Update") }
                            else -> OutlinedButton(onClick = { state.installCbmm() }, enabled = busy == null && cbmm != null) { Text("Reinstall") }
                        }
                        if (mod.installed != null) OutlinedButton(onClick = { state.removeCbmm() }, enabled = busy == null) { Text("Remove") }
                    }
                }
            }
        }
        items(io.github.catdesufr.catberry.install.PHONE_TOOLS, key = { it.id }) { app -> PhoneToolCard(state, app, busy == null) }
        items(pcTools, key = { it.id }) { t ->
            Card(
                Modifier.fillMaxWidth().clickable { ctx.open("https://github.com/$REPO/tree/${t.id}#readme") },
                colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface),
                shape = RoundedCornerShape(16.dp),
            ) {
                Row(Modifier.padding(16.dp), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text(t.name, fontWeight = FontWeight.Bold)
                        Text(t.what, color = Color.Gray, style = MaterialTheme.typography.bodySmall)
                    }
                    Spacer(Modifier.width(8.dp))
                    Badge("PC only", Color.Gray)
                }
            }
        }
        item { Spacer(Modifier.height(8.dp)) }
    }
}

/** spotifyao, ac and mtools: separate apps catberry installs, updates and opens. */
@Composable
private fun PhoneToolCard(state: AppState, app: io.github.catdesufr.catberry.install.PhoneApp, idle: Boolean) {
    val ctx = LocalContext.current
    val releases by state.releases.collectAsState()
    val tick by state.installedTick.collectAsState()
    val newest = remember(releases) { state.newestOf(app)?.let { versionOf(it.tag) } }
    val have = remember(tick) { io.github.catdesufr.catberry.install.SelfUpdater.installedVersion(ctx, app.pkg) }
    val update = have != null && newest != null && io.github.catdesufr.catberry.data.compareVersions(newest, have) > 0
    Section("${app.name}  ·  ${app.title}") {
        Text(app.what + " Also on PC.", style = MaterialTheme.typography.bodyMedium)
        Text(
            "Installed: ${have ?: "no"}   ·   Newest: ${newest ?: "none yet"}",
            color = Color.Gray, style = MaterialTheme.typography.bodySmall,
        )
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            when {
                have == null -> Button(onClick = { state.installApk(ctx, app) }, enabled = idle && newest != null) { Text("Install") }
                update -> Button(onClick = { state.installApk(ctx, app) }, enabled = idle) { Text("Update") }
            }
            if (have != null) OutlinedButton(onClick = {
                ctx.packageManager.getLaunchIntentForPackage(app.pkg)?.let { ctx.startActivity(it) }
            }) { Text("Open") }
        }
    }
}
