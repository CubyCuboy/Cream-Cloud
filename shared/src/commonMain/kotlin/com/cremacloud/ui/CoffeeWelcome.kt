package com.cremacloud.ui

import androidx.compose.foundation.Canvas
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
internal fun CoffeeWelcome(replay: Int, theme: CremaAppTheme, buttonStyle: ButtonStyle, saving: Boolean = false) {
    val scheme = theme.colorScheme()
    val aero = buttonStyle == ButtonStyle.FRUTIGER
    val backdrop = lerp(Color(0xFF141218), scheme.primary, if (aero) .16f else .27f)
    val light = lerp(Color.White, scheme.primary, .09f)
    val backgroundModifier = remember(backdrop, scheme.primary, aero) {
        if (aero) Modifier.background(Brush.radialGradient(listOf(lerp(backdrop, scheme.primary, .52f), backdrop)))
        else Modifier
    }
    val atlas = imageResource(welcomeAtlas(theme, buttonStyle))
    val label = if (saving) "Preparando CreamCloud" else "Bienvenida a CreamCloud"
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
                Text("CreamCloud", fontWeight = FontWeight.SemiBold, style = MaterialTheme.typography.headlineMedium)
                Text(if (saving) "Guardando tu configuración…" else "Tu espacio para jugar y guardar",
                    style = MaterialTheme.typography.bodyMedium, color = light.copy(alpha = .84f))
            }
        }
    }
}
