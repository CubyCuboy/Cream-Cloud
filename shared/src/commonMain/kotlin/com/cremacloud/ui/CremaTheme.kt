package com.cremacloud.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

private val CremaLightColors = lightColorScheme(
    primary = Color(0xFF4E2A12),
    onPrimary = Color(0xFFFFFFFF),
    primaryContainer = Color(0xFFF1DCC6),
    onPrimaryContainer = Color(0xFF2B1606),
    secondary = Color(0xFF8A5A2B),
    onSecondary = Color(0xFFFFFFFF),
    secondaryContainer = Color(0xFFFCE2C8),
    onSecondaryContainer = Color(0xFF2C1804),
    tertiary = Color(0xFF3E7C5B),
    onTertiary = Color(0xFFFFFFFF),
    tertiaryContainer = Color(0xFFD6EFE0),
    onTertiaryContainer = Color(0xFF032112),
    background = Color(0xFFFAF3EA),
    onBackground = Color(0xFF221912),
    surface = Color(0xFFFFFDF8),
    onSurface = Color(0xFF221912),
    surfaceVariant = Color(0xFFF0E3D4),
    onSurfaceVariant = Color(0xFF57483A),
    outline = Color(0xFF8C7A68),
    outlineVariant = Color(0xFFE2D3C3),
    surfaceTint = Color(0xFF4E2A12)
)

private val CremaDarkColors = darkColorScheme(
    primary = Color(0xFFEBC9A6),
    onPrimary = Color(0xFF452207),
    primaryContainer = Color(0xFF5A341D),
    onPrimaryContainer = Color(0xFFF6DEC8),
    secondary = Color(0xFFE2BC94),
    onSecondary = Color(0xFF41250B),
    secondaryContainer = Color(0xFF593720),
    onSecondaryContainer = Color(0xFFFBE7D2),
    tertiary = Color(0xFF97D9B5),
    onTertiary = Color(0xFF00391E),
    tertiaryContainer = Color(0xFF1B5337),
    onTertiaryContainer = Color(0xFFD3F5E1),
    background = Color(0xFF15100B),
    onBackground = Color(0xFFF0E5DA),
    surface = Color(0xFF1D1711),
    onSurface = Color(0xFFF0E5DA),
    surfaceVariant = Color(0xFF4B3D31),
    onSurfaceVariant = Color(0xFFD6C4B3),
    outline = Color(0xFFA08D7C),
    outlineVariant = Color(0xFF3A2F26),
    surfaceTint = Color(0xFFEBC9A6)
)

@Composable
fun CremaCloudTheme(
    darkTheme: Boolean = false,
    content: @Composable () -> Unit
) {
    MaterialTheme(
        colorScheme = if (darkTheme) CremaDarkColors else CremaLightColors,
        content = content
    )
}
