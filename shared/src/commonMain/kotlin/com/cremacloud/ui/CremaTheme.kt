package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.LocalRippleConfiguration
import androidx.compose.material3.RippleConfiguration
import androidx.compose.material.ripple.RippleAlpha

import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.shape.CutCornerShape
import androidx.compose.material3.ColorScheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Shapes
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.unit.dp

/**
 * Temas disponibles en Crema Cloud con estética Wii U / Nintendo:
 * azul Nintendo, superficies blancas y acentos rojo/amarillo.
 * El valor seleccionado se persiste mediante [storageValue] (DataStore).
 */
enum class CremaAppTheme(
    private val displayNameKey: String,
    val storageValue: String
) {
    WIIU_CLASICO("ui_wii_u_clasico_93be7522", "wiiu_azul"),
    WIIU_PASTEL("ui_wii_u_pastel_1da74986", "wiiu_pastel"),
    WIIU_NEON("ui_wii_u_neon_8b16395c", "wiiu_neon"),
    WIIU_VERDE("ui_wii_u_verde_3b377d16", "wiiu_verde"),
    WIIU_CAFE("ui_wii_u_cafe_cc200a5e", "wiiu_cafe");

    val displayName: String get() = tr(displayNameKey)


    companion object {
        fun fromStored(value: String?): CremaAppTheme =
            entries.firstOrNull { it.storageValue == value } ?: WIIU_CLASICO
    }
}

// ─── Paleta Nintendo / Wii U ────────────────────────────────────────────────
/** Brightness is independent of palette and button material. */
enum class AppearanceMode(val storageValue: String, private val displayNameKey: String) {
    LIGHT("light", "ui_claro_21f72c3c"),
    DARK("dark", "ui_oscuro_36c9b4bb"),
    SYSTEM("system", "appearance_mode_system");

    val displayName: String get() = tr(displayNameKey)
    internal fun isDark(systemDark: Boolean): Boolean = when (this) {
        LIGHT -> false
        DARK -> true
        SYSTEM -> systemDark
    }
    companion object {
        fun fromStored(value: String?): AppearanceMode =
            entries.firstOrNull { it.storageValue == value } ?: SYSTEM
    }
}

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

/** WCAG contrast for opaque theme roles and custom controls. */
internal fun themeContrast(a: Color, b: Color): Float {
    val x = a.luminance()
    val y = b.luminance()
    return (maxOf(x, y) + .05f) / (minOf(x, y) + .05f)
}

internal fun themeInk(background: Color, preferred: Color = Color.Unspecified): Color {
    if (preferred != Color.Unspecified && themeContrast(background, preferred) >= 4.5f) return preferred
    return if (themeContrast(background, Color.White) >= themeContrast(background, Color.Black))
        Color.White else Color.Black
}

/** Preserve each accent hue while making it readable as text/icon on surfaces. */
private fun accessibleAccent(seed: Color, dark: Boolean, backgrounds: List<Color>): Color {
    val target = if (dark) Color.White else Color.Black
    // A little headroom for the modest Aero and hover overlays.
    for (step in 0..20) {
        val candidate = lerp(seed, target, step / 20f)
        if (backgrounds.all { themeContrast(candidate, it) >= 4.8f }) return candidate
    }
    return target
}

private fun paletteVariant(base: ColorScheme, dark: Boolean, originallyDark: Boolean): ColorScheme {
    val sameMode = dark == originallyDark
    val defaults = if (dark) darkColorScheme() else lightColorScheme()
    val neutral = if (dark) Color(0xFF101116) else Color(0xFFFAFAFB)
    val background = if (sameMode) base.background else lerp(neutral, base.primary, if (dark) .075f else .045f)
    val surface = if (sameMode) base.surface else lerp(neutral, base.primary, if (dark) .115f else .018f)
    val variant = if (sameMode) base.surfaceVariant else lerp(neutral, base.primary, if (dark) .21f else .115f)
    val primary = accessibleAccent(base.primary, dark, listOf(surface, background, variant))
    val secondary = accessibleAccent(base.secondary, dark, listOf(surface, background, variant))
    val tertiary = accessibleAccent(base.tertiary, dark, listOf(surface, background, variant))
    val primaryContainer = if (sameMode) base.primaryContainer else lerp(surface, primary, if (dark) .23f else .17f)
    val secondaryContainer = if (sameMode) base.secondaryContainer else lerp(surface, secondary, if (dark) .23f else .17f)
    val tertiaryContainer = if (sameMode) base.tertiaryContainer else lerp(surface, tertiary, if (dark) .23f else .17f)
    val ink = if (dark) lerp(Color.White, base.primary, .05f) else lerp(Color(0xFF15171C), base.primary, .08f)
    val muted = if (dark) lerp(ink, Color(0xFF979AA3), .36f) else lerp(ink, Color(0xFF626571), .48f)
    val containerLowest = lerp(surface, if (dark) Color.Black else Color.White, .12f)
    val containerLow = lerp(surface, primary, .025f)
    val container = lerp(surface, primary, .045f)
    val containerHigh = lerp(surface, primary, .065f)
    val containerHighest = lerp(surface, primary, .09f)
    val surfaceInk = themeInk(surface, if (sameMode) base.onSurface else ink)
    val onVariant = themeInk(variant, if (sameMode) base.onSurfaceVariant else muted)
    val inverse = if (dark) Color(0xFFF2F0F2) else Color(0xFF22252C)
    val outline = accessibleAccent(if (sameMode) base.outline else muted, dark, listOf(surface, background))
    val error = accessibleAccent(defaults.error, dark, listOf(surface, background, variant))
    // Fixed accent roles stay identical across light/dark, as Material expects.
    val primaryFixed = lerp(Color.White, base.primary, .22f)
    val primaryFixedDim = lerp(Color.White, base.primary, .35f)
    val secondaryFixed = lerp(Color.White, base.secondary, .22f)
    val secondaryFixedDim = lerp(Color.White, base.secondary, .35f)
    val tertiaryFixed = lerp(Color.White, base.tertiary, .22f)
    val tertiaryFixedDim = lerp(Color.White, base.tertiary, .35f)
    val fixedInk = Color(0xFF101116)
    return defaults.copy(
        primary = primary, onPrimary = themeInk(primary, base.onPrimary),
        primaryContainer = primaryContainer, onPrimaryContainer = themeInk(primaryContainer, ink),
        secondary = secondary, onSecondary = themeInk(secondary, base.onSecondary),
        secondaryContainer = secondaryContainer, onSecondaryContainer = themeInk(secondaryContainer, ink),
        tertiary = tertiary, onTertiary = themeInk(tertiary, base.onTertiary),
        tertiaryContainer = tertiaryContainer, onTertiaryContainer = themeInk(tertiaryContainer, ink),
        background = background, onBackground = themeInk(background, if (sameMode) base.onBackground else ink),
        surface = surface, onSurface = surfaceInk,
        surfaceVariant = variant, onSurfaceVariant = onVariant,
        outline = outline, outlineVariant = lerp(surface, outline, .28f),
        surfaceTint = primary, inverseSurface = inverse, inverseOnSurface = themeInk(inverse),
        inversePrimary = accessibleAccent(base.primary, !dark, listOf(inverse)),
        error = error, onError = themeInk(error, defaults.onError),
        errorContainer = defaults.errorContainer, onErrorContainer = themeInk(defaults.errorContainer, defaults.onErrorContainer),
        surfaceBright = lerp(surface, Color.White, if (dark) .08f else .12f),
        surfaceDim = lerp(surface, Color.Black, if (dark) .12f else .055f),
        surfaceContainerLowest = containerLowest, surfaceContainerLow = containerLow,
        surfaceContainer = container, surfaceContainerHigh = containerHigh,
        surfaceContainerHighest = containerHighest,
        primaryFixed = primaryFixed, primaryFixedDim = primaryFixedDim,
        onPrimaryFixed = themeInk(primaryFixedDim, fixedInk), onPrimaryFixedVariant = themeInk(primaryFixedDim, fixedInk),
        secondaryFixed = secondaryFixed, secondaryFixedDim = secondaryFixedDim,
        onSecondaryFixed = themeInk(secondaryFixedDim, fixedInk), onSecondaryFixedVariant = themeInk(secondaryFixedDim, fixedInk),
        tertiaryFixed = tertiaryFixed, tertiaryFixedDim = tertiaryFixedDim,
        onTertiaryFixed = themeInk(tertiaryFixedDim, fixedInk), onTertiaryFixedVariant = themeInk(tertiaryFixedDim, fixedInk)
    )
}

private val paletteSchemes: Map<Pair<CremaAppTheme, Boolean>, ColorScheme> by lazy {
    CremaAppTheme.entries.flatMap { theme ->
        val base = when (theme) {
            CremaAppTheme.WIIU_CLASICO -> WiiUClasicoColors
            CremaAppTheme.WIIU_PASTEL -> WiiUPastelColors
            CremaAppTheme.WIIU_NEON -> WiiUNeonColors
            CremaAppTheme.WIIU_VERDE -> WiiUVerdeColors
            CremaAppTheme.WIIU_CAFE -> WiiUCafeColors
        }
        listOf(false, true).map { dark ->
            (theme to dark) to paletteVariant(base, dark, theme == CremaAppTheme.WIIU_NEON)
        }
    }.toMap()
}

internal fun CremaAppTheme.colorScheme(dark: Boolean = this == CremaAppTheme.WIIU_NEON): ColorScheme =
    paletteSchemes.getValue(this to dark)

/**
 * Aplica el tema seleccionado sin remontar el contenido, las formas redondeadas
 * estilo Wii U y el estilo de botones elegido (Sólido / Frutiger Aero).
 */
internal val LocalSystemBarAppearance = staticCompositionLocalOf<((Boolean) -> Unit)?> { null }

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun CremaAppTheme(
    theme: CremaAppTheme,
    buttonStyle: ButtonStyle = ButtonStyle.SOLIDO,
    appearanceMode: AppearanceMode = AppearanceMode.SYSTEM,
    decoration: DecorationPrefs? = null,
    reducedMotion: Boolean? = null,
    content: @Composable () -> Unit
) {
    val inheritedDecoration=LocalDecoration.current
    val inheritedMotion=LocalReducedMotion.current
    val dark = appearanceMode.isDark(isSystemInDarkTheme())
    val colors = remember(theme, dark) { theme.colorScheme(dark) }
    val updateBars = LocalSystemBarAppearance.current
    SideEffect { updateBars?.invoke(!dark) }
    val feedback = RippleConfiguration(
        color = colors.primary,
        rippleAlpha = RippleAlpha(draggedAlpha = .10f, focusedAlpha = .13f, hoveredAlpha = .09f, pressedAlpha = .14f)
    )
    CompositionLocalProvider(LocalButtonStyle provides buttonStyle, LocalRippleConfiguration provides feedback,
        LocalDecoration provides (decoration ?: inheritedDecoration), LocalReducedMotion provides (reducedMotion ?: inheritedMotion)) {
        MaterialTheme(
            colorScheme = colors,
            shapes = if (buttonStyle == ButtonStyle.RETRO) Shapes(extraSmall=CutCornerShape(3.dp),
                small=CutCornerShape(4.dp),medium=CutCornerShape(6.dp),large=CutCornerShape(8.dp),extraLarge=CutCornerShape(9.dp)) else CremaShapes,
            content = content
        )
    }
}
