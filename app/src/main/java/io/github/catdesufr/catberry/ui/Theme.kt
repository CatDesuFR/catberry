package io.github.catdesufr.catberry.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

val Berry = Color(0xFFB98CFF)
val Leaf = Color(0xFF7BD88F)
val Night = Color(0xFF141120)
val Card = Color(0xFF1E1A2E)

private val colors = darkColorScheme(
    primary = Berry,
    secondary = Leaf,
    background = Night,
    surface = Card,
    surfaceVariant = Color(0xFF2A2540),
    onPrimary = Color(0xFF1A1030),
)

@Composable
fun CatberryTheme(content: @Composable () -> Unit) = MaterialTheme(colorScheme = colors, content = content)
