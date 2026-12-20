package io.github.catdesufr.catberry.mtools

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowDownward
import androidx.compose.material.icons.filled.ArrowUpward
import androidx.compose.material.icons.filled.Close
import androidx.compose.material3.Button
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import io.github.catdesufr.catberry.touch.CatTheme
import io.github.catdesufr.catberry.touch.Macro
import io.github.catdesufr.catberry.touch.Section
import io.github.catdesufr.catberry.touch.Step
import io.github.catdesufr.catberry.touch.TouchService
import io.github.catdesufr.catberry.touch.TurnOnCard
import io.github.catdesufr.catberry.touch.label

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        MacroStore.load(this)
        enableEdgeToEdge()
        setContent { CatTheme { MtScreen { moveTaskToBack(true) } } }
    }
}

private fun repeatText(n: Int) = when (n) {
    0 -> "until stopped"
    1 -> "once"
    else -> "$n times"
}

@Composable
private fun MtScreen(leave: () -> Unit) {
    val service by TouchService.current.collectAsState()
    val macros by MacroStore.macros.collectAsState()
    var editing by remember { mutableStateOf<Int?>(null) }
    editing?.let { i ->
        val m = macros.getOrNull(i)
        if (m != null) {
            BackHandler { editing = null }
            Editor(m, onDone = { edited ->
                if (edited != null) MacroStore.set(macros.toMutableList().also { it[i] = edited })
                editing = null
            })
            return
        }
    }
    LazyColumn(
        Modifier.fillMaxSize().background(MaterialTheme.colorScheme.background).safeDrawingPadding(),
        contentPadding = PaddingValues(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        item {
            Text("mtools", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold, color = Color.White)
            Text("Macros: taps, swipes and waits, played once or on repeat.", color = Color.Gray)
        }
        if (service == null) item { TurnOnCard("mtools") }
        item {
            Section("New Macro") {
                Text(
                    "Press Record, open the app you want, press ● on the floating bar and do the taps and swipes " +
                        "(they still work as usual). Press ■ to save. Pauses between them are kept.",
                    style = MaterialTheme.typography.bodySmall, color = Color.Gray,
                )
                Button(onClick = {
                    (service as? MtService)?.record { steps -> MacroStore.set(MacroStore.macros.value + Macro(MacroStore.newName(), steps)) }
                    leave()
                }, enabled = service != null) { Text("Record") }
            }
        }
        itemsIndexed(macros, key = { i, m -> "$i-${m.name}" }) { i, m ->
            Section(m.name) {
                Text("${m.steps.size} steps · plays ${repeatText(m.repeat)}", color = Color.Gray, style = MaterialTheme.typography.bodySmall)
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Button(onClick = { (service as? MtService)?.showPlayer(m); leave() }, enabled = service != null) { Text("Play") }
                    OutlinedButton(onClick = { editing = i }) { Text("Edit") }
                    TextButton(onClick = { MacroStore.set(macros.filterIndexed { j, _ -> j != i }) }) { Text("Delete") }
                }
            }
        }
    }
}

@Composable
private fun Editor(start: Macro, onDone: (Macro?) -> Unit) {
    var name by remember { mutableStateOf(start.name) }
    var repeat by remember { mutableStateOf(start.repeat.toString()) }
    var steps by remember { mutableStateOf(start.steps) }
    fun move(i: Int, by: Int) {
        val j = i + by
        if (j !in steps.indices) return
        steps = steps.toMutableList().also { val t = it[i]; it[i] = it[j]; it[j] = t }
    }
    LazyColumn(
        Modifier.fillMaxSize().background(MaterialTheme.colorScheme.background).safeDrawingPadding(),
        contentPadding = PaddingValues(16.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        item {
            OutlinedTextField(name, { name = it.take(40) }, label = { Text("Name") }, singleLine = true, modifier = Modifier.fillMaxWidth())
        }
        item {
            OutlinedTextField(
                repeat, { repeat = it.filter(Char::isDigit).take(6) },
                label = { Text("Play how many times (0 = until stopped)") }, singleLine = true,
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number), modifier = Modifier.fillMaxWidth(),
            )
        }
        itemsIndexed(steps) { i, s ->
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (s is Step.Wait) {
                    OutlinedTextField(
                        s.ms.toString(),
                        { v -> v.filter(Char::isDigit).take(7).toLongOrNull()?.let { ms -> steps = steps.toMutableList().also { it[i] = Step.Wait(ms) } } },
                        label = { Text("Wait (ms)") }, singleLine = true,
                        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number), modifier = Modifier.weight(1f),
                    )
                } else {
                    Text(s.label(), Modifier.weight(1f), color = Color.White)
                }
                IconButton(onClick = { move(i, -1) }) { Icon(Icons.Filled.ArrowUpward, "Move up") }
                IconButton(onClick = { move(i, 1) }) { Icon(Icons.Filled.ArrowDownward, "Move down") }
                IconButton(onClick = { steps = steps.filterIndexed { j, _ -> j != i } }) { Icon(Icons.Filled.Close, "Remove") }
            }
        }
        item {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedButton(onClick = { steps = steps + Step.Wait(500) }) { Text("Add Wait") }
                Button(onClick = {
                    onDone(Macro(name.ifBlank { start.name }, steps, repeat.toIntOrNull() ?: 1))
                }) { Text("Save") }
                TextButton(onClick = { onDone(null) }) { Text("Cancel") }
            }
        }
        item { androidx.compose.foundation.layout.Spacer(Modifier.width(1.dp)) }
    }
}
