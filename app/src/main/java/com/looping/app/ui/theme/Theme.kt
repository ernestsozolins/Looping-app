package com.looping.app.ui.theme

import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

val Accent = Color(0xFF6C5CE7)
val AccentAlt = Color(0xFF00CEC9)
val RecordRed = Color(0xFFE74C5C)
val Surface0 = Color(0xFF0E0E12)
val Surface1 = Color(0xFF17171F)
val Surface2 = Color(0xFF21212B)

private val DarkColors = darkColorScheme(
    primary = Accent,
    secondary = AccentAlt,
    tertiary = RecordRed,
    background = Surface0,
    surface = Surface1,
    surfaceVariant = Surface2,
)

private val LightColors = lightColorScheme(
    primary = Accent,
    secondary = AccentAlt,
    tertiary = RecordRed,
)

@Composable
fun LoopingTheme(
    darkTheme: Boolean = isSystemInDarkTheme(),
    content: @Composable () -> Unit
) {
    MaterialTheme(
        colorScheme = if (darkTheme) DarkColors else LightColors,
        typography = Typography(),
        content = content
    )
}
