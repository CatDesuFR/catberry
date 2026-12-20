package io.github.catdesufr.catberry.ac

import android.content.Context
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import io.github.catdesufr.catberry.touch.CatTheme
import io.github.catdesufr.catberry.touch.MAX_TAPS_PER_SECOND
import io.github.catdesufr.catberry.touch.Section
import io.github.catdesufr.catberry.touch.TouchService
import io.github.catdesufr.catberry.touch.TurnOnCard

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent { CatTheme { AcScreen { moveTaskToBack(true) } } }
    }
}

@Composable
private fun AcScreen(leave: () -> Unit) {
    val ctx = androidx.compose.ui.platform.LocalContext.current
    val prefs = remember { ctx.getSharedPreferences("ac", Context.MODE_PRIVATE) }
    val service by TouchService.current.collectAsState()
    var rate by remember { mutableFloatStateOf(prefs.getFloat("rate", 10f)) }
    var count by remember { mutableStateOf(prefs.getInt("count", 0).let { if (it == 0) "" else it.toString() }) }
    Column(
        Modifier.fillMaxSize().background(MaterialTheme.colorScheme.background).safeDrawingPadding()
            .verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Text("ac", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold, color = Color.White)
        Text("Autoclicker: taps one spot for you, as fast or slow as you like.", color = Color.Gray)
        if (service == null) TurnOnCard("ac")
        Section("Clicking") {
            Text("Taps per second: ${if (rate >= 1f) "%.0f".format(rate) else "%.1f".format(rate)}", color = Color.White)
            Slider(
                value = rate,
                onValueChange = { rate = if (it >= 1f) Math.round(it).toFloat() else Math.round(it * 10) / 10f },
                valueRange = 0.5f..MAX_TAPS_PER_SECOND,
            )
            OutlinedTextField(
                value = count,
                onValueChange = { s -> count = s.filter(Char::isDigit).take(7) },
                label = { Text("Stop after (taps)") },
                placeholder = { Text("Empty: until you stop it") },
                singleLine = true,
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
                modifier = Modifier.fillMaxWidth(),
            )
            Button(
                onClick = {
                    val n = count.toIntOrNull() ?: 0
                    prefs.edit().putFloat("rate", rate).putInt("count", n).apply()
                    (service as? AcService)?.showClicker(rate, n)
                    leave()
                },
                enabled = service != null,
            ) { Text("Show Floating Button") }
            Text(
                "Drag the target to where you want taps, then press ▶ on the bar. ■ stops, ✕ hides both. " +
                    "Drag the bar by its edges if it's in the way.",
                color = Color.Gray, style = MaterialTheme.typography.bodySmall,
            )
        }
    }
}
