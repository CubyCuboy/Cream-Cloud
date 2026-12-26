package com.cremacloud.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Outline
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.graphics.drawscope.translate
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import com.cremacloud.core.tr
import com.cremacloud.workspaceWallpaper
import kotlin.math.sin

/** Durable textual IDs, independent of palette, language or material. */
enum class WorkspaceWallpaper(val stored: String, private val nameKey: String) {
    ORIGINAL("original", "decor_original"), BEANS("beans", "decor_beans"),
    GRID("grid", "decor_grid"), PAPER("paper", "decor_paper"), STARS("stars", "decor_stars"),
    DECO("deco", "decor_deco"), MOUNTAINS("mountains", "decor_mountains"),
    BUBBLES("bubbles", "decor_bubbles"), CONTOURS("contours", "decor_contours"),
    CUPS("cups", "decor_cups"), LEAVES("leaves", "decor_leaves");
    val label get()=tr(nameKey)
    companion object { fun fromStored(value: String?) = entries.firstOrNull { it.stored == value } ?: ORIGINAL }
}
enum class PanelPattern(val stored: String, private val nameKey: String, internal val art: WorkspaceWallpaper) {
    NONE("none", "decor_none", WorkspaceWallpaper.ORIGINAL),
    BEANS("beans", "decor_roasted", WorkspaceWallpaper.BEANS),
    WAVES("waves", "decor_waves", WorkspaceWallpaper.CONTOURS),
    DOTS("dots", "decor_dots", WorkspaceWallpaper.STARS),
    CIRCUIT("circuit", "decor_circuit", WorkspaceWallpaper.GRID),
    SCANLINES("scanlines", "decor_scanlines", WorkspaceWallpaper.PAPER);
    val label get()=tr(nameKey)
    companion object { fun fromStored(value: String?) = entries.firstOrNull { it.stored == value } ?: NONE }
}
data class DecorationPrefs(
    val wallpaper: WorkspaceWallpaper = WorkspaceWallpaper.ORIGINAL,
    val panel: PanelPattern = PanelPattern.NONE
)
internal val LocalDecoration = staticCompositionLocalOf { DecorationPrefs() }
internal val LocalReducedMotion = staticCompositionLocalOf { false }

/** Actual path geometry; stepped at 2 logical pixels and never a pixel filter on content. */
internal object RetroStepShape : Shape {
    override fun createOutline(size: Size, layoutDirection: LayoutDirection, density: Density): Outline {
        val step = with(density) { 2.dp.toPx() }.coerceAtMost(minOf(size.width, size.height) / 8f)
        val w = size.width; val h = size.height; val s = step
        return Outline.Generic(Path().apply {
            moveTo(3*s,0f); lineTo(w-3*s,0f); lineTo(w-3*s,s); lineTo(w-s,s); lineTo(w-s,3*s)
            lineTo(w,3*s); lineTo(w,h-3*s); lineTo(w-s,h-3*s); lineTo(w-s,h-s)
            lineTo(w-3*s,h-s); lineTo(w-3*s,h); lineTo(3*s,h); lineTo(3*s,h-s)
            lineTo(s,h-s); lineTo(s,h-3*s); lineTo(0f,h-3*s); lineTo(0f,3*s)
            lineTo(s,3*s); lineTo(s,s); lineTo(3*s,s); close()
        })
    }
}
@Composable internal fun materialShape(fallback: Shape): Shape =
    if (LocalButtonStyle.current == ButtonStyle.RETRO) RetroStepShape else fallback

/** Depth only below and to the left: hard pixel offset for Retro, soft fade for other materials. */
internal fun Modifier.directionalDepth(shape: Shape, tint: Color, retro: Boolean, strong: Boolean = true): Modifier =
    drawWithCache {
        val outline = shape.createOutline(size, layoutDirection, this)
        val path = when (outline) {
            is Outline.Generic -> outline.path
            is Outline.Rectangle -> Path().apply { addRect(outline.rect) }
            is Outline.Rounded -> Path().apply { addRoundRect(outline.roundRect) }
        }
        val step = (if (strong) 5.dp else 3.dp).toPx()
        val shadow = lerp(tint, Color.Black, .76f)
        val count = if (retro) 1 else 5
        onDrawBehind {
            for (i in count downTo 1) {
                val distance = step * i / count
                translate(-distance, distance) {
                    if (retro) drawPath(path, shadow.copy(alpha=.79f))
                    else drawPath(path, Brush.verticalGradient(
                        listOf(shadow.copy(alpha = 0f), shadow.copy(alpha = if (strong) .08f else .045f),
                            shadow.copy(alpha = if (strong) .12f else .065f)), startY=0f, endY=size.height.coerceAtLeast(1f)))
                }
            }
        }
    }

/** Build bounded vector geometry once per surface size / selection. */
internal fun decorationPath(art: WorkspaceWallpaper, width: Float, height: Float, stride: Float, panel: PanelPattern? = null): Path {
    val p = Path()
    if (width <= 0f || height <= 0f || stride <= 0f) return p
    if (panel == PanelPattern.SCANLINES) {
        val pitch = (stride / 5f).coerceAtLeast(3f)
        var y = 0f
        while (y <= height) { p.moveTo(0f,y); p.lineTo(width,y); y += pitch }
        return p
    }
    if (panel == PanelPattern.CIRCUIT) {
        val pitch = stride * .65f
        var x = 0f
        while (x <= width + pitch) {
            p.moveTo(x, height); p.lineTo(x, height*.47f); p.lineTo(x+pitch*.42f,height*.26f); p.lineTo(x+pitch*.82f,height*.26f)
            x += pitch
        }
        return p
    }
    when (art) {
        WorkspaceWallpaper.ORIGINAL -> Unit
        WorkspaceWallpaper.GRID -> {
            var x=0f; while(x<=width){p.moveTo(x,0f);p.lineTo(x,height);x+=stride*.65f}
            var y=0f; while(y<=height){p.moveTo(0f,y);p.lineTo(width,y);y+=stride*.65f}
        }
        WorkspaceWallpaper.PAPER -> {
            for (row in 0..(height/(stride*.48f)).toInt()) for (col in 0..(width/(stride*.48f)).toInt()) {
                val x=(col+.13f+((row+col)%4)*.19f)*stride*.48f
                val y=(row+.17f+((row*3+col)%5)*.12f)*stride*.48f
                p.moveTo(x,y);p.lineTo(x+stride*.08f,y+.2f)
            }
        }
        WorkspaceWallpaper.CONTOURS, WorkspaceWallpaper.MOUNTAINS -> {
            val pitch = if(panel==PanelPattern.WAVES) (height*.34f).coerceAtLeast(4f) else stride*.52f
            var y=-pitch
            while(y<=height+pitch){
                var x=0f;p.moveTo(0f,y)
                while(x<=width+stride/7f){
                    val wave=if(art==WorkspaceWallpaper.MOUNTAINS) kotlin.math.abs((x/stride)%2f-1f)*pitch*.65f
                        else sin(x/stride*.85f+y/pitch*.6f)*pitch*.44f
                    p.lineTo(x,y+wave);x+=stride/7f
                };y+=pitch
            }
        }
        else -> {
            val rows=(height/stride).toInt()+2;val cols=(width/stride).toInt()+2
            for(row in 0..rows) for(col in 0..cols){
                val x=(col+.25f+if(row%2==0)0f else -.5f)*stride
                val y=(row+.3f)*stride
                val r=stride*.17f
                when(art){
                    WorkspaceWallpaper.BEANS -> {
                        p.addOval(Rect(x-r,y-r*.72f,x+r,y+r*.72f))
                        p.moveTo(x-r*.7f,y+r*.35f); p.cubicTo(x-r*.15f,y-r*.55f,x+r*.1f,y+r*.5f,x+r*.76f,y-r*.35f)
                    }
                    WorkspaceWallpaper.STARS -> {
                        p.moveTo(x-r*.4f,y);p.lineTo(x+r*.4f,y);p.moveTo(x,y-r*.4f);p.lineTo(x,y+r*.4f)
                        p.addOval(Rect(x+r*.9f,y+r*.8f,x+r*1.22f,y+r*1.12f))
                    }
                    WorkspaceWallpaper.DECO -> {
                        p.moveTo(x-r*1.3f,y+r);p.quadraticTo(x,y-r*1.9f,x+r*1.3f,y+r)
                        p.moveTo(x-r*.8f,y+r);p.quadraticTo(x,y-r*.9f,x+r*.8f,y+r)
                    }
                    WorkspaceWallpaper.BUBBLES -> {
                        p.addOval(Rect(x-r,y-r,x+r,y+r));p.addOval(Rect(x+r*.85f,y+r*.6f,x+r*1.7f,y+r*1.45f))
                    }
                    WorkspaceWallpaper.CUPS -> {
                        p.moveTo(x-r,y-r*.6f);p.lineTo(x+r,y-r*.6f);p.quadraticTo(x+r,y+r,x,y+r);p.quadraticTo(x-r,y+r,x-r,y-r*.6f)
                        p.moveTo(x+r,y-r*.35f);p.cubicTo(x+r*2,y-r*.63f,x+r*2,y+r*.62f,x+r*.66f,y+r*.52f)
                        p.moveTo(x-r*1.2f,y+r*1.3f);p.lineTo(x+r*1.37f,y+r*1.3f)
                    }
                    WorkspaceWallpaper.LEAVES -> {
                        p.moveTo(x-r,y+r);p.quadraticTo(x-r*1.5f,y-r,x+r*1.25f,y-r);p.quadraticTo(x+r*.85f,y+r*1.3f,x-r,y+r)
                        p.moveTo(x-r,y+r);p.lineTo(x+r*.85f,y-r*.7f)
                    }
                    else -> Unit
                }
            }
        }
    }
    return p
}

/** Only the bottom 18% is decorated; compact controls remain completely clear. */
internal fun Modifier.panelFooter(pattern: PanelPattern, tint: Color): Modifier = drawWithCache {
    val height = size.height * .18f
    val path = decorationPath(pattern.art, size.width, height, 33.dp.toPx(), pattern)
    val color = tint.copy(alpha = .15f)
    onDrawBehind {
        if(pattern != PanelPattern.NONE && size.height >= 86.dp.toPx()) {
            clipRect(top=size.height-height) {
                translate(top=size.height-height) {
                    drawPath(path,color,style=Stroke(1.dp.toPx(),cap=StrokeCap.Round))
                }
            }
        }
    }
}

@Composable
internal fun DecorationPicker(selection: DecorationPrefs, onSelect: (DecorationPrefs) -> Unit) {
    val colors=MaterialTheme.colorScheme
    val style=LocalButtonStyle.current
    @Composable fun <T> Grid(choices: List<T>, selected: T, label: (T)->String, preview: @Composable (T, Modifier)->Unit, choose:(T)->Unit) {
        BoxWithConstraints(Modifier.fillMaxWidth()) {
            val columns=if(maxWidth>=460.dp) 3 else 2
            Column(Modifier.selectableGroup(),verticalArrangement=Arrangement.spacedBy(9.dp)) {
                choices.chunked(columns).forEach { row ->
                    Row(horizontalArrangement=Arrangement.spacedBy(9.dp)) {
                        row.forEach { value ->
                            val active=value==selected
                            Surface(Modifier.weight(1f).selectable(active,role=Role.RadioButton,onClick={choose(value)}),
                                shape=materialShape(MaterialTheme.shapes.medium),color=colors.surface,
                                border=BorderStroke(if(active) 2.dp else 1.dp,if(active) colors.primary else colors.outlineVariant)) {
                                Column(Modifier.padding(8.dp),verticalArrangement=Arrangement.spacedBy(5.dp)) {
                                    preview(value,Modifier.fillMaxWidth().height(88.dp))
                                    Text(label(value),style=MaterialTheme.typography.labelMedium)
                                }
                            }
                        }
                        repeat(columns-row.size){Spacer(Modifier.weight(1f))}
                    }
                }
            }
        }
    }
    SettingsCard(tr("decor_wallpapers")) {
        Grid(WorkspaceWallpaper.entries,selection.wallpaper,{it.label},{ value, modifier ->
            Box(modifier.workspaceWallpaper(colors.background,colors.primary,style==ButtonStyle.FRUTIGER,value))
        }){onSelect(selection.copy(wallpaper=it))}
    }
    SettingsCard(tr("decor_panels")) {
        Grid(PanelPattern.entries,selection.panel,{it.label},{ value, modifier ->
            Box(modifier.heightIn(min=86.dp).background(colors.surfaceContainerHigh).panelFooter(value,colors.primary))
        }){onSelect(selection.copy(panel=it))}
    }
}
