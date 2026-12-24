package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.foundation.BorderStroke
import androidx.compose.animation.animateColorAsState
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ProvideTextStyle
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.cremacloud.core.WorkspaceCue

/**
 * Estilo de botones de la app (opción global, se cambia en caliente).
 * - SOLIDO: botones Material 3 rellenos y opacos (estilo actual).
 * - FRUTIGER: estética Frutiger Aero / liquid glass según el skill
 *   `frutiger-aero-design`: vidrio Aero, botones gel con reflejo al 50%,
 *   resplandor exterior acuático y bordes luminosos.
 */
enum class ButtonStyle(private val displayNameKey: String, val storageValue: String) {
    SOLIDO("ui_solido_b93e1ba5", "solido"),
    FRUTIGER("ui_frutiger_aero_02de380f", "frutiger"), RETRO("decor_retro", "retro");

    val displayName: String get() = tr(displayNameKey)


    companion object {
        fun fromStored(value: String?): ButtonStyle =
            entries.firstOrNull { it.storageValue == value } ?: SOLIDO
    }
}

/** Estilo de botones activo en toda la app. */
val LocalButtonStyle = staticCompositionLocalOf { ButtonStyle.SOLIDO }

// ─── Constantes y pinceles del skill Frutiger Aero ──────────────────────────
private val AquaDeep = Color(0xFF005BB5)

/** Degradado de vidrio Aero (spec del skill: 0.65 / 0.25 / 0.15 / 0.35). */
private fun aeroGlassOverlay(strength: Float) = Brush.verticalGradient(
    0.00f to Color.White.copy(alpha = 0.65f * strength),
    0.50f to Color.White.copy(alpha = 0.25f * strength),
    0.51f to Color.White.copy(alpha = 0.15f * strength),
    1.00f to Color.White.copy(alpha = 0.35f * strength)
)

/** Reflejo gel superior con corte semiduro al 50% de altura. */
private fun GelGlossBrush(topAlpha: Float = 0.72f): Brush = Brush.verticalGradient(
    colorStops = arrayOf(
        0.00f to Color.White.copy(alpha = topAlpha),
        0.46f to Color.White.copy(alpha = topAlpha * 0.45f),
        0.50f to Color.Transparent,
        1.00f to Color.Transparent
    )
)

/** Resalte interior superior (inset 0 1px 1px rgba(255,255,255,.9)). */
@Composable
private fun BoxScope.InnerTopHighlight(shape: Shape, alpha: Float = 0.30f) {
    Box(
        modifier = Modifier
            .matchParentSize()
            .clip(shape)
            .background(
                Brush.verticalGradient(
                    colorStops = arrayOf(
                        0.00f to Color.White.copy(alpha = alpha),
                        0.30f to Color.White.copy(alpha = 0.08f),
                        1.00f to Color.Transparent
                    )
                )
            )
    )
}

/** Oscurecimiento al presionar (efecto táctil del gel). */
internal fun aeroButtonStateLayer(ink: Color, pressed: Boolean, hovered: Boolean, focused: Boolean): Color =
    ink.copy(alpha = when {
        pressed -> .16f
        hovered || focused -> .09f
        else -> 0f
    })

@Composable
private fun BoxScope.AeroButtonOverlay(shape: Shape, input: MutableInteractionSource, ink: Color) {
    val pressed by input.collectIsPressedAsState()
    val hovered by input.collectIsHoveredAsState()
    val focused by input.collectIsFocusedAsState()
    val layer by animateColorAsState(aeroButtonStateLayer(ink, pressed, hovered, focused), label = "Aero button state")
    Box(Modifier.matchParentSize().clip(shape).background(layer))
    if (focused) Box(Modifier.matchParentSize().border(2.dp, ink.copy(alpha = .7f), shape))
}

@Composable
private fun FrutigerFilledButton(
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    shape: Shape,
    content: @Composable RowScope.() -> Unit
) {
    val primary = lerp(MaterialTheme.colorScheme.primary, Color(0xFF111820), 0.66f)
    val interactionSource = remember { MutableInteractionSource() }
    val pressed by interactionSource.collectIsPressedAsState()
    val bodyGradient = Brush.verticalGradient(
        colorStops = arrayOf(
            0.00f to lerp(primary, MaterialTheme.colorScheme.primary, 0.13f),
            0.48f to primary,
            0.50f to lerp(primary, Color.Black, 0.30f),
            1.00f to lerp(primary, MaterialTheme.colorScheme.primary, 0.16f)
        )
    )
    Box(
        modifier = modifier
            .alpha(if (enabled) 1f else 0.38f)
            .shadow(
                elevation = if (pressed) 4.dp else 8.dp,
                shape = shape,
                ambientColor = Color.Black.copy(alpha = 0.28f),
                spotColor = Color.Black.copy(alpha = 0.32f)
            )
            .clip(shape)
            .background(bodyGradient)
            .background(GelGlossBrush(topAlpha = 0.20f))
            .border(
                width = 1.dp,
                brush = Brush.verticalGradient(
                    listOf(Color.White.copy(alpha = 0.90f), Color.White.copy(alpha = 0.25f))
                ),
                shape = shape
            )
            .clickable(
                interactionSource = interactionSource,
                indication = null,
                enabled = enabled,
                role = Role.Button,
                onClick = onClick
            )
            .heightIn(min = 40.dp)
            .padding(horizontal = 16.dp, vertical = 8.dp),
        contentAlignment = Alignment.Center
    ) {
        AeroButtonOverlay(shape, interactionSource, MaterialTheme.colorScheme.primaryContainer)
        CompositionLocalProvider(LocalContentColor provides Color.White) {
            Row(
                modifier = Modifier.offset(y = if (pressed) 1.dp else 0.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                ProvideTextStyle(MaterialTheme.typography.labelLarge) { content() }
            }
        }
    }
}

@Composable
private fun FrutigerOutlinedButton(
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    shape: Shape,
    content: @Composable RowScope.() -> Unit
) {
    val primary = MaterialTheme.colorScheme.primary
    val surface = MaterialTheme.colorScheme.surface
    val dark = surface.luminance() < 0.35f
    val interactionSource = remember { MutableInteractionSource() }
    val pressed by interactionSource.collectIsPressedAsState()
    Box(
        modifier = modifier
            .alpha(if (enabled) 1f else 0.38f)
            .shadow(
                elevation = if (pressed) 3.dp else 5.dp,
                shape = shape,
                ambientColor = Color.Black.copy(alpha = 0.22f),
                spotColor = Color.Black.copy(alpha = 0.28f)
            )
            .clip(shape)
            .background(
                Brush.verticalGradient(
                    colors = listOf(
                        lerp(surface, primary, if (dark) 0.12f else 0.09f).copy(alpha = 0.88f),
                        surface.copy(alpha = 0.40f)
                    )
                )
            )
            .background(GelGlossBrush(topAlpha = if (dark) 0.12f else 0.52f))
            .border(BorderStroke(1.dp, primary.copy(alpha = 0.75f)), shape)
            .clickable(
                interactionSource = interactionSource,
                indication = null,
                enabled = enabled,
                role = Role.Button,
                onClick = onClick
            )
            .heightIn(min = 40.dp)
            .padding(horizontal = 16.dp, vertical = 8.dp),
        contentAlignment = Alignment.Center
    ) {
        AeroButtonOverlay(shape, interactionSource, MaterialTheme.colorScheme.primary)
        CompositionLocalProvider(LocalContentColor provides MaterialTheme.colorScheme.onSurface) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                ProvideTextStyle(MaterialTheme.typography.labelLarge) { content() }
            }
        }
    }
}

@Composable
private fun FrutigerTextButton(
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    content: @Composable RowScope.() -> Unit
) {
    val primary = MaterialTheme.colorScheme.primary
    val shape = CircleShape
    val interactionSource = remember { MutableInteractionSource() }
    val pressed by interactionSource.collectIsPressedAsState()
    Box(
        modifier = modifier
            .alpha(if (enabled) 1f else 0.38f)
            .shadow(
                elevation = if (pressed) 2.dp else 3.dp,
                shape = shape,
                ambientColor = Color.Black.copy(alpha = 0.18f),
                spotColor = Color.Black.copy(alpha = 0.22f)
            )
            .clip(shape)
            .background(primary.copy(alpha = 0.12f))
            .background(GelGlossBrush(topAlpha = if (MaterialTheme.colorScheme.surface.luminance() < 0.35f) 0.12f else 0.45f))
            .border(BorderStroke(1.dp, Color.White.copy(alpha = 0.30f)), shape)
            .clickable(
                interactionSource = interactionSource,
                indication = null,
                enabled = enabled,
                role = Role.Button,
                onClick = onClick
            )
            .heightIn(min = 40.dp)
            .padding(horizontal = 12.dp, vertical = 6.dp),
        contentAlignment = Alignment.Center
    ) {
        AeroButtonOverlay(shape, interactionSource, MaterialTheme.colorScheme.primary)
        CompositionLocalProvider(LocalContentColor provides MaterialTheme.colorScheme.onSurface) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                ProvideTextStyle(MaterialTheme.typography.labelLarge) { content() }
            }
        }
    }
}

/**
 * Contenedor estilo vidrio Aero (spec del skill): superficie translúcida en
 * capas, brillo superior, borde blanco al 70% y sombra acuática exterior.
 */
@Composable
fun GlassSurface(
    modifier: Modifier = Modifier,
    shape: Shape = CremaShapes.large,
    containerColor: Color = MaterialTheme.colorScheme.surface.copy(alpha = 0.45f),
    borderColor: Color = MaterialTheme.colorScheme.outlineVariant,
    elevation: Dp = 8.dp,
    effectTint: Color = MaterialTheme.colorScheme.primary,
    content: @Composable () -> Unit
) {
    val style = LocalButtonStyle.current
    val actualShape = materialShape(shape)
    val pattern = LocalDecoration.current.panel
    if (style != ButtonStyle.FRUTIGER) {
        // Estética sólida: contenedor opaco estilo Material, sin brillos ni vidrio.
        val solidColor = containerColor.compositeOver(MaterialTheme.colorScheme.background)
        Box(
            modifier = modifier
                .directionalDepth(actualShape,effectTint,style == ButtonStyle.RETRO,elevation>=4.dp)
                .clip(actualShape)
                .background(solidColor)
                .border(BorderStroke(if(style==ButtonStyle.RETRO) 2.dp else 1.dp, borderColor), actualShape)
        ) {
            Box(Modifier.matchParentSize().panelFooter(pattern,effectTint))
            content()
        }
    } else {
        val base = containerColor.compositeOver(MaterialTheme.colorScheme.background)
        val gloss = if (base.luminance() < 0.35f) 0.22f else 1f
        Box(
            modifier = modifier
                .directionalDepth(actualShape,effectTint,false,elevation>=4.dp)
                .clip(shape)
                .background(
                    Brush.verticalGradient(
                        colors = listOf(lerp(containerColor, Color.White, 0.30f * gloss), containerColor)
                    )
                )
                .background(aeroGlassOverlay(gloss))
                .border(
                    width = 1.dp,
                    brush = Brush.verticalGradient(
                        listOf(lerp(borderColor, Color.White, 0.65f * gloss), borderColor)
                    ),
                    shape = shape
                )
        ) {
            Box(
                modifier = Modifier
                    .matchParentSize()
                    .clip(shape)
                    .background(
                        Brush.verticalGradient(
                            listOf(Color.Transparent, effectTint.copy(alpha = 0.12f))
                        )
                    )
            )
            InnerTopHighlight(shape, alpha = 0.28f * gloss)
            Box(Modifier.matchParentSize().panelFooter(pattern,effectTint))
            content()
        }
    }
}

/**
 * Botón relleno. En estilo SOLIDO delega en Material 3; en FRUTIGER aplica
 * el acabado gel / vidrio Aero.
 */
@Composable
internal fun Button(
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    shape: Shape? = null,
    colors: androidx.compose.material3.ButtonColors = ButtonDefaults.buttonColors(),
    cue: WorkspaceCue? = WorkspaceCue.ACCEPT,
    content: @Composable RowScope.() -> Unit
) {
    val action = workspaceSoundAction(cue, onClick)
    val style = LocalButtonStyle.current
    val effectiveShape = if(style == ButtonStyle.RETRO) RetroStepShape else shape ?: when(style) {
        ButtonStyle.FRUTIGER -> CremaShapes.extraLarge
        else -> CremaShapes.medium
    }
    when (style) {
        ButtonStyle.SOLIDO, ButtonStyle.RETRO -> FeedbackMaterialButton(
            cue = null, onClick = action,
            modifier = if(style==ButtonStyle.RETRO) modifier.directionalDepth(effectiveShape,MaterialTheme.colorScheme.primary,true,false) else modifier,
            enabled = enabled,
            shape = effectiveShape,
            colors = colors,
            content = content
        )
        ButtonStyle.FRUTIGER -> FrutigerFilledButton(action, modifier, enabled, effectiveShape, content)
    }
}

/**
 * Botón contorneado. Sólido delega en Material 3; Frutiger usa glass outline.
 */
@Composable
internal fun OutlinedButton(
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    shape: Shape? = null,
    cue: WorkspaceCue? = WorkspaceCue.KEY,
    content: @Composable RowScope.() -> Unit
) {
    val action = workspaceSoundAction(cue, onClick)
    val style = LocalButtonStyle.current
    val effectiveShape = if(style==ButtonStyle.RETRO) RetroStepShape else shape ?: when(style){
        ButtonStyle.FRUTIGER -> CremaShapes.large
        else -> CremaShapes.medium
    }
    when (style) {
        ButtonStyle.SOLIDO, ButtonStyle.RETRO -> FeedbackMaterialOutlinedButton(
            cue = null, onClick = action,
            modifier = if(style==ButtonStyle.RETRO) modifier.directionalDepth(effectiveShape,MaterialTheme.colorScheme.primary,true,false) else modifier,
            enabled = enabled,
            shape = effectiveShape,
            content = content
        )
        ButtonStyle.FRUTIGER -> FrutigerOutlinedButton(action, modifier, enabled, effectiveShape, content)
    }
}

/**
 * Botón de texto. Sólido delega en Material 3; Frutiger usa píldora gel.
 */
@Composable
internal fun TextButton(
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    cue: WorkspaceCue? = WorkspaceCue.KEY,
    content: @Composable RowScope.() -> Unit
) {
    val action = workspaceSoundAction(cue, onClick)
    when (LocalButtonStyle.current) {
        ButtonStyle.SOLIDO, ButtonStyle.RETRO -> FeedbackMaterialTextButton(
            cue = null, onClick = action,
            modifier = modifier,
            enabled = enabled,
            content = content
        )
        ButtonStyle.FRUTIGER -> FrutigerTextButton(action, modifier, enabled, content)
    }
}
