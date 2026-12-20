package io.github.catdesufr.catberry.touch

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp

val Berry = Color(0xFFB98CFF)
val Leaf = Color(0xFF7BD88F)

private val colors = darkColorScheme(
    primary = Berry,
    secondary = Leaf,
    background = Color(0xFF141120),
    surface = Color(0xFF1E1A2E),
    surfaceVariant = Color(0xFF2A2540),
    onPrimary = Color(0xFF1A1030),
)

@Composable
fun CatTheme(content: @Composable () -> Unit) = MaterialTheme(colorScheme = colors, content = content)

@Composable
fun Section(title: String, content: @Composable () -> Unit) {
    Card(
        Modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface),
        shape = RoundedCornerShape(16.dp),
    ) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text(title, fontWeight = FontWeight.Bold, style = MaterialTheme.typography.titleMedium)
            content()
        }
    }
}

/** Shown until the accessibility service is on: how to turn it on (and Android 13+'s extra step). */
@Composable
fun TurnOnCard(appName: String) {
    val ctx = LocalContext.current
    Section("Turn On $appName") {
        Text(
            "$appName taps for you through Android's accessibility service. Open Accessibility, find $appName " +
                "(under Installed apps or Downloaded apps) and turn it on.",
            style = MaterialTheme.typography.bodyMedium,
        )
        Text(
            "If Android says the setting is restricted: open App info, tap ⋮ (top right), " +
                "choose \"Allow restricted settings\", then try again.",
            color = Color.Gray, style = MaterialTheme.typography.bodySmall,
        )
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(onClick = { ctx.startActivity(TouchService.accessibilitySettings()) }) { Text("Open Accessibility") }
            OutlinedButton(onClick = { ctx.startActivity(TouchService.appInfo(ctx)) }) { Text("App Info") }
        }
    }
}
