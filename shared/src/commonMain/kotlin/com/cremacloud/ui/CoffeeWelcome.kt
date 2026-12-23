package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.FilterQuality
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.semantics.paneTitle
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import cremacloud.shared.generated.resources.*
import kotlinx.coroutines.delay
import org.jetbrains.compose.resources.imageResource
import kotlin.math.roundToInt

private const val atlasColumns = 6
private const val atlasRows = 3
private const val frameDurationMs = 37L

internal fun welcomeAtlas(theme: CremaAppTheme, style: ButtonStyle) = when (theme) {
    CremaAppTheme.WIIU_CLASICO -> if (style == ButtonStyle.FRUTIGER) Res.drawable.welcome_clasico_aero else Res.drawable.welcome_clasico_solid
    CremaAppTheme.WIIU_PASTEL -> if (style == ButtonStyle.FRUTIGER) Res.drawable.welcome_pastel_aero else Res.drawable.welcome_pastel_solid
    CremaAppTheme.WIIU_NEON -> if (style == ButtonStyle.FRUTIGER) Res.drawable.welcome_neon_aero else Res.drawable.welcome_neon_solid
    CremaAppTheme.WIIU_VERDE -> if (style == ButtonStyle.FRUTIGER) Res.drawable.welcome_verde_aero else Res.drawable.welcome_verde_solid
    CremaAppTheme.WIIU_CAFE -> if (style == ButtonStyle.FRUTIGER) Res.drawable.welcome_cafe_aero else Res.drawable.welcome_cafe_solid
}

/** Blits one cell of a bundled atlas. No live steam paths or frame generation. */
@Composable
internal fun CoffeeWelcome(replay: Int, theme: CremaAppTheme, buttonStyle: ButtonStyle, saving: Boolean = false,
                           appearanceMode: AppearanceMode = AppearanceMode.SYSTEM) {
    val dark = appearanceMode.isDark(isSystemInDarkTheme())
    val scheme = theme.colorScheme(dark)
    val aero = buttonStyle == ButtonStyle.FRUTIGER
    val backdrop = lerp(scheme.background, scheme.primary, if (aero) .07f else .035f)
    val light = themeInk(backdrop, scheme.onBackground)
    val backgroundModifier = remember(backdrop, scheme.primary, aero) {
        if (aero) Modifier.background(Brush.radialGradient(listOf(lerp(backdrop, scheme.primary, if (dark) .18f else .10f), backdrop)))
        else Modifier
    }
    val atlas = imageResource(welcomeAtlas(theme, buttonStyle))
    val label = if (saving) tr("ui_preparando_creamcloud_cc3d44e5") else tr("ui_bienvenida_a_creamcloud_fb070114")
    Surface(Modifier.fillMaxSize().semantics { paneTitle = label }, color = backdrop, contentColor = light) {
        Box(Modifier.fillMaxSize().then(backgroundModifier), contentAlignment = Alignment.Center) {
            Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(10.dp)) {
                var frame by remember(replay, atlas) { mutableIntStateOf(0) }
                LaunchedEffect(replay, atlas) {
                    if (atlas.width < atlasColumns || atlas.height < atlasRows) return@LaunchedEffect
                    repeat(atlasColumns * atlasRows - 1) {
                        delay(frameDurationMs)
                        frame++
                    }
                }
                Canvas(Modifier.size(158.dp)) {
                    val w = atlas.width / atlasColumns
                    val h = atlas.height / atlasRows
                    if (w > 0 && h > 0) drawImage(
                        atlas, srcOffset = IntOffset(frame % atlasColumns * w, frame / atlasColumns * h),
                        srcSize = IntSize(w, h), dstSize = IntSize(size.width.roundToInt(), size.height.roundToInt()),
                        filterQuality = FilterQuality.Low
                    )
                }
                Text(tr("ui_creamcloud_e6c7525f"), fontWeight = FontWeight.SemiBold, style = MaterialTheme.typography.headlineMedium)
                Text(if (saving) tr("ui_guardando_tu_configuracion_09b80b48") else tr("ui_tu_espacio_para_jugar_ffd1546e"),
                    style = MaterialTheme.typography.bodyMedium, color = light.copy(alpha = .84f))
            }
        }
    }
}
