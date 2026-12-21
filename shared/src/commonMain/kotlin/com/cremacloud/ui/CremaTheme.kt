package com.cremacloud.ui

import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.LocalRippleConfiguration
import androidx.compose.material3.RippleConfiguration
import androidx.compose.material.ripple.RippleAlpha

import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.ColorScheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Shapes
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp

/**
 * Temas disponibles en Crema Cloud con estética Wii U / Nintendo:
 * azul Nintendo, superficies blancas y acentos rojo/amarillo.
 * El valor seleccionado se persiste mediante [storageValue] (DataStore).
 */
enum class CremaAppTheme(
    val displayName: String,
    val storageValue: String
) {
    WIIU_CLASICO("Wii U clásico", "wiiu_azul"),
    WIIU_PASTEL("Wii U pastel", "wiiu_pastel"),
    WIIU_NEON("Wii U neón", "wiiu_neon"),
    WIIU_VERDE("Wii U verde", "wiiu_verde"),
    WIIU_CAFE("Wii U café", "wiiu_cafe");

    val modeLabel: String get() = if (this == WIIU_NEON) "Oscuro" else "Claro"

    companion object {
        fun fromStored(value: String?): CremaAppTheme =
            entries.firstOrNull { it.storageValue == value } ?: WIIU_CLASICO
    }
}

// ─── Paleta Nintendo / Wii U ────────────────────────────────────────────────
private val SurfaceWhite = Color(0xFFFFFFFF)

/** Formas globales redondeadas estilo consola (Wii U / Nintendo). */
val CremaShapes = Shapes(
    extraSmall = RoundedCornerShape(6.dp),
    small = RoundedCornerShape(10.dp),
    medium = RoundedCornerShape(14.dp),
    large = RoundedCornerShape(18.dp),
    extraLarge = RoundedCornerShape(24.dp)
)

// ─── Esquemas ──────────────────────────────────────────────────────────────
private val WiiUPastelColors = lightColorScheme(
    primary = Color(0xFFD96C9E),
    onPrimary = SurfaceWhite,
    primaryContainer = Color(0xFFFFDCEB),
    onPrimaryContainer = Color(0xFF5A1B3A),
    secondary = Color(0xFF8FA9D9),
    onSecondary = SurfaceWhite,
    secondaryContainer = Color(0xFFDCE6F7),
    onSecondaryContainer = Color(0xFF243B63),
    tertiary = Color(0xFF7FBF9F),
    onTertiary = SurfaceWhite,
    tertiaryContainer = Color(0xFFDBF0E4),
    onTertiaryContainer = Color(0xFF1F4631),
    background = Color(0xFFFFF0F6),
    onBackground = Color(0xFF3A2330),
    surface = Color(0xFFFFF9FC),
    onSurface = Color(0xFF3A2330),
    surfaceVariant = Color(0xFFF0DFE8),
    onSurfaceVariant = Color(0xFF61505A),
    outline = Color(0xFF917B87),
    outlineVariant = Color(0xFFDFC9D4),
    surfaceTint = Color(0xFFD96C9E)
)

private val WiiUNeonColors = darkColorScheme(
    primary = Color(0xFF00C2FF),
    onPrimary = Color(0xFF002B3D),
    primaryContainer = Color(0xFF00415C),
    onPrimaryContainer = Color(0xFFB5EBFF),
    secondary = Color(0xFFFF4D8D),
    onSecondary = Color(0xFF510026),
    secondaryContainer = Color(0xFF73003B),
    onSecondaryContainer = Color(0xFFFFD9E5),
    tertiary = Color(0xFFFFD500),
    onTertiary = Color(0xFF3A2E00),
    tertiaryContainer = Color(0xFF554400),
    onTertiaryContainer = Color(0xFFFFF1A8),
    background = Color(0xFF0B1420),
    onBackground = Color(0xFFE1EDF7),
    surface = Color(0xFF121D2B),
    onSurface = Color(0xFFE1EDF7),
    surfaceVariant = Color(0xFF37424E),
    onSurfaceVariant = Color(0xFFBBC7D3),
    outline = Color(0xFF85919D),
    outlineVariant = Color(0xFF37424E),
    surfaceTint = Color(0xFF00C2FF)
)

private val WiiUClasicoColors = lightColorScheme(
    primary = Color(0xFF005FBE),
    onPrimary = SurfaceWhite,
    primaryContainer = Color(0xFFD6E9FF),
    onPrimaryContainer = Color(0xFF00264B),
    secondary = Color(0xFF0C7BD6),
    onSecondary = SurfaceWhite,
    secondaryContainer = Color(0xFFD6E9FF),
    onSecondaryContainer = Color(0xFF00264B),
    tertiary = Color(0xFF00A8E8),
    onTertiary = Color(0xFF00344D),
    tertiaryContainer = Color(0xFFCDE9FF),
    onTertiaryContainer = Color(0xFF00344D),
    background = Color(0xFFF0F6FC),
    onBackground = Color(0xFF16212B),
    surface = SurfaceWhite,
    onSurface = Color(0xFF16212B),
    surfaceVariant = Color(0xFFDFE8F0),
    onSurfaceVariant = Color(0xFF45535F),
    outline = Color(0xFF76828E),
    outlineVariant = Color(0xFFC1CCD6),
    surfaceTint = Color(0xFF005FBE)
)

private val WiiUVerdeColors = lightColorScheme(
    primary = Color(0xFF2E8B57),
    onPrimary = SurfaceWhite,
    primaryContainer = Color(0xFFC9EAD6),
    onPrimaryContainer = Color(0xFF0B3D24),
    secondary = Color(0xFF3FA575),
    onSecondary = SurfaceWhite,
    secondaryContainer = Color(0xFFD6F0E2),
    onSecondaryContainer = Color(0xFF15402A),
    tertiary = Color(0xFF7CB342),
    onTertiary = SurfaceWhite,
    tertiaryContainer = Color(0xFFE4F2D6),
    onTertiaryContainer = Color(0xFF2A4A12),
    background = Color(0xFFF0F7F0),
    onBackground = Color(0xFF1D2B22),
    surface = SurfaceWhite,
    onSurface = Color(0xFF1D2B22),
    surfaceVariant = Color(0xFFDEEBE1),
    onSurfaceVariant = Color(0xFF4A5D50),
    outline = Color(0xFF74847A),
    outlineVariant = Color(0xFFC2D2C7),
    surfaceTint = Color(0xFF2E8B57)
)

private val WiiUCafeColors = lightColorScheme(
    primary = Color(0xFF6F4E37),
    onPrimary = SurfaceWhite,
    primaryContainer = Color(0xFFEAD9C8),
    onPrimaryContainer = Color(0xFF2B1A10),
    secondary = Color(0xFFA67B5B),
    onSecondary = SurfaceWhite,
    secondaryContainer = Color(0xFFF0E0D0),
    onSecondaryContainer = Color(0xFF3F2B1C),
    tertiary = Color(0xFF8B5A2B),
    onTertiary = SurfaceWhite,
    tertiaryContainer = Color(0xFFECD9C6),
    onTertiaryContainer = Color(0xFF3A2612),
    background = Color(0xFFF7F0E6),
    onBackground = Color(0xFF2E231A),
    surface = Color(0xFFFFFDF9),
    onSurface = Color(0xFF2E231A),
    surfaceVariant = Color(0xFFEDE2D4),
    onSurfaceVariant = Color(0xFF5F5347),
    outline = Color(0xFF998677),
    outlineVariant = Color(0xFFDCD0C2),
    surfaceTint = Color(0xFF6F4E37)
)

/** ColorScheme de cada tema (interna, usada por la UI y los previews). */
internal fun CremaAppTheme.colorScheme(): ColorScheme = when (this) {
    CremaAppTheme.WIIU_CLASICO -> WiiUClasicoColors
    CremaAppTheme.WIIU_PASTEL -> WiiUPastelColors
    CremaAppTheme.WIIU_NEON -> WiiUNeonColors
    CremaAppTheme.WIIU_VERDE -> WiiUVerdeColors
    CremaAppTheme.WIIU_CAFE -> WiiUCafeColors
}

/**
 * Aplica el tema seleccionado sin remontar el contenido, las formas redondeadas
 * estilo Wii U y el estilo de botones elegido (Sólido / Frutiger Aero).
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun CremaAppTheme(
    theme: CremaAppTheme,
    buttonStyle: ButtonStyle = ButtonStyle.SOLIDO,
    content: @Composable () -> Unit
) {
    val colors = theme.colorScheme()
    val feedback = RippleConfiguration(
        color = colors.primary,
        rippleAlpha = RippleAlpha(draggedAlpha = .10f, focusedAlpha = .13f, hoveredAlpha = .09f, pressedAlpha = .14f)
    )
    CompositionLocalProvider(LocalButtonStyle provides buttonStyle, LocalRippleConfiguration provides feedback) {
        MaterialTheme(
            colorScheme = colors,
            shapes = CremaShapes,
            content = content
        )
    }
}
