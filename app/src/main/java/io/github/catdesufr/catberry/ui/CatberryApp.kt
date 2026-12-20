package io.github.catdesufr.catberry.ui

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Dashboard
import androidx.compose.material.icons.filled.Extension
import androidx.compose.material.icons.filled.People
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import androidx.lifecycle.viewmodel.compose.viewModel
import io.github.catdesufr.catberry.install.GeodeFolder

enum class Tab(val label: String, val icon: ImageVector) {
    Dashboard("Dashboard", Icons.Filled.Dashboard),
    Tools("Tools", Icons.Filled.Extension),
    Creators("Creators", Icons.Filled.People),
}

@Composable
fun CatberryApp(state: AppState = viewModel()) = CatberryTheme {
    var tab by rememberSaveable { mutableStateOf(Tab.Dashboard) }
    val busy by state.busy.collectAsState()
    val message by state.message.collectAsState()
    val snackbar = remember { SnackbarHostState() }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) { r ->
        r.data?.data?.let { state.folderPicked(it) }
    }

    LaunchedEffect(message) {
        message?.let {
            snackbar.showSnackbar(it)
            state.consumeMessage()
        }
    }
    // A song shared from the SoundCloud app: save it, and show where (Tools).
    val shared by io.github.catdesufr.catberry.MainActivity.shared.collectAsState()
    LaunchedEffect(shared) {
        shared?.let { text ->
            io.github.catdesufr.catberry.MainActivity.shared.value = null
            tab = Tab.Tools
            state.saveSoundCloud(io.github.catdesufr.catberry.data.linkInSharedText(text) ?: text)
        }
    }
    // Geode may have been installed, or the mod changed, while we were away.
    LifecycleResumeEffect(Unit) {
        state.refreshMod()
        state.recheckInstalled()
        onPauseOrDispose { }
    }

    Scaffold(
        snackbarHost = { SnackbarHost(snackbar) },
        bottomBar = {
            NavigationBar {
                Tab.entries.forEach { t ->
                    NavigationBarItem(
                        selected = tab == t,
                        onClick = { tab = t },
                        icon = { Icon(t.icon, contentDescription = null) },
                        label = { Text(t.label) },
                    )
                }
            }
        },
    ) { inner ->
        Column(Modifier.fillMaxSize().padding(inner)) {
            busy?.let {
                LinearProgressIndicator(Modifier.fillMaxWidth())
                Text(it, Modifier.padding(horizontal = 16.dp, vertical = 4.dp))
            }
            Box(Modifier.fillMaxSize()) {
                when (tab) {
                    Tab.Dashboard -> DashboardScreen(state)
                    Tab.Tools -> ToolsScreen(state) { picker.launch(GeodeFolder.pickIntent()) }
                    Tab.Creators -> CreatorsScreen(state)
                }
            }
        }
    }
}
