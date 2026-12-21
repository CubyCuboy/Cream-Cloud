package com.cremacloud

import androidx.compose.foundation.layout.Spacer
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.unit.dp
import com.cremacloud.ui.ButtonStyle
import com.cremacloud.ui.LocalButtonStyle

internal enum class WorkspaceMotif(path: String) {
    LINK("M4 9 H18 L25 16 H38 M11 3 H22 L32 12 H41 M8 17 H15 L21 23 H30"),
    CLOUD("M4 15 C10 9 16 9 22 15 S34 21 41 15 M11 6 C17 1 22 2 27 7 S36 12 42 6 M29 22 Q35 26 42 22"),
    LIBRARY("M5 17 L11 11 L17 17 M15 13 L22 6 L29 13 M26 9 L34 1 L42 9 M29 21 L35 15 L41 21"),
    USB("M4 17 H19 Q23 17 23 13 V11 Q23 7 27 7 H40 M30 3 V11 M35 3 V11 M6 22 H14"),
    TRANSFERS("M4 7 H21 M17 3 L21 7 L17 11 M39 17 H22 M26 13 L22 17 L26 21");

    val linework: Path = PathParser().parsePathString(path).toPath()
}

/** Only the corner art changes by destination; size, clicks and accessibility are untouched. */
@Composable
internal fun WorkspaceCornerPattern(motif: WorkspaceMotif, tint: Color, modifier: Modifier) {
    val glass = LocalButtonStyle.current == ButtonStyle.FRUTIGER
    Spacer(modifier.drawWithCache {
        val unit = minOf(1.dp.toPx(), size.width / 115f, size.height / 46f)
        val stroke = Stroke(1.15f, cap = StrokeCap.Round, join = StrokeJoin.Round)
        val upperInk = tint.copy(alpha = if (glass) .28f else .22f)
        val lowerInk = tint.copy(alpha = .19f)
        onDrawBehind {
            if (unit <= 0f) return@onDrawBehind
            withTransform({
                translate(size.width - 48f * unit, 4f * unit)
                scale(unit, unit, Offset.Zero)
            }) {
                drawPath(motif.linework, upperInk, style = stroke)
                drawCircle(upperInk, 1.2f, Offset(44f, 13f))
            }
            withTransform({
                translate(4f * unit, size.height - 8f * unit)
                scale(unit, unit, Offset.Zero)
            }) {
                drawLine(lowerInk, Offset(6f, 3f), Offset(20f, 3f), 1f, StrokeCap.Round)
                drawLine(lowerInk, Offset(13f, 6f), Offset(27f, 6f), 1f, StrokeCap.Round)
                drawCircle(lowerInk, 1.05f, Offset(24f, 3f))
            }
        }
    })
}
