package com.cremacloud.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.material3.FilterChipDefaults
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.semantics.Role
import com.cremacloud.core.WorkspaceCue

@Composable
internal fun Modifier.workspacePressFeedback(input: MutableInteractionSource): Modifier {
    val pressed by input.collectIsPressedAsState()
    val hovered by input.collectIsHoveredAsState()
    val focused by input.collectIsFocusedAsState()
    val reduce=LocalReducedMotion.current
    val scale by animateFloatAsState(if (pressed&&!reduce) .97f else 1f, tween(if(reduce) 0 else 115), label = "Button press")
    val lift by animateFloatAsState(if (hovered && !pressed && !reduce) -1f else 0f, tween(if(reduce) 0 else 145), label = "Button hover")
    val focusInk=MaterialTheme.colorScheme.primary
    return graphicsLayer { scaleX = scale; scaleY = scale; translationY = lift.dp.toPx() }
        .drawWithContent {
            drawContent()
            if(focused){
                val inset=2.dp.toPx()
                if(size.width>2*inset && size.height>2*inset)
                    drawRect(focusInk,Offset(inset,inset),Size(size.width-2*inset,size.height-2*inset),style=Stroke(2.dp.toPx()))
            }
        }
}

@Composable
internal fun IconButton(
    onClick: () -> Unit, modifier: Modifier = Modifier, enabled: Boolean = true,
    colors: androidx.compose.material3.IconButtonColors = IconButtonDefaults.iconButtonColors(),
    interactionSource: MutableInteractionSource? = null,
    cue: WorkspaceCue? = WorkspaceCue.KEY, content: @Composable () -> Unit
) {
    val input = interactionSource ?: remember { MutableInteractionSource() }
    androidx.compose.material3.IconButton(onClick = workspaceSoundAction(cue, onClick),
        modifier = modifier.workspacePressFeedback(input), enabled = enabled, colors = colors,
        interactionSource = input, content = content)
}

@Composable
internal fun FilterChip(
    selected: Boolean, onClick: () -> Unit, label: @Composable () -> Unit,
    modifier: Modifier = Modifier, enabled: Boolean = true, leadingIcon: @Composable (() -> Unit)? = null,
    trailingIcon: @Composable (() -> Unit)? = null,
    shape: Shape = FilterChipDefaults.shape,
    colors: androidx.compose.material3.SelectableChipColors = FilterChipDefaults.filterChipColors(
        selectedContainerColor = MaterialTheme.colorScheme.secondaryContainer,
        selectedLabelColor = MaterialTheme.colorScheme.onSecondaryContainer,
        selectedLeadingIconColor = MaterialTheme.colorScheme.onSecondaryContainer
    )
) {
    val input = remember { MutableInteractionSource() }
    androidx.compose.material3.FilterChip(
        selected = selected, onClick = workspaceSoundAction(WorkspaceCue.TAB, onClick),
        label = label, modifier = modifier.workspacePressFeedback(input), enabled = enabled,
        leadingIcon = leadingIcon, trailingIcon = trailingIcon, shape = shape, colors = colors, interactionSource = input
    )
}

@Composable
internal fun Switch(
    checked: Boolean, onCheckedChange: ((Boolean) -> Unit)?, modifier: Modifier = Modifier,
    thumbContent: @Composable (() -> Unit)? = null, enabled: Boolean = true,
    colors: androidx.compose.material3.SwitchColors = SwitchDefaults.colors()
) {
    val play = LocalWorkspaceCue.current
    androidx.compose.material3.Switch(
        checked = checked, onCheckedChange = onCheckedChange?.let { action ->
            { next -> play(if (next) WorkspaceCue.CONTROL_ON else WorkspaceCue.CONTROL_OFF); action(next) }
        }, modifier = modifier, thumbContent = thumbContent, enabled = enabled, colors = colors
    )
}

@Composable
internal fun Modifier.workspaceClickable(
    enabled: Boolean = true, onClickLabel: String? = null, role: Role? = null,
    cue: WorkspaceCue = WorkspaceCue.KEY, onClick: () -> Unit
): Modifier = clickable(enabled = enabled, onClickLabel = onClickLabel, role = role, onClick = workspaceSoundAction(cue, onClick))

@Composable
internal fun FeedbackMaterialTextButton(
    onClick: () -> Unit, modifier: Modifier = Modifier, enabled: Boolean = true,
    shape: Shape = ButtonDefaults.shape, colors: androidx.compose.material3.ButtonColors = ButtonDefaults.textButtonColors(),
    contentPadding: PaddingValues = ButtonDefaults.TextButtonContentPadding,
    cue: WorkspaceCue? = WorkspaceCue.KEY, content: @Composable RowScope.() -> Unit
) {
    val input = remember { MutableInteractionSource() }
    androidx.compose.material3.TextButton(onClick = workspaceSoundAction(cue, onClick),
        modifier = modifier.workspacePressFeedback(input), enabled = enabled, shape = shape, colors = colors,
        contentPadding = contentPadding, interactionSource = input, content = content)
}

@Composable
internal fun FeedbackMaterialButton(
    onClick: () -> Unit, modifier: Modifier = Modifier, enabled: Boolean = true,
    shape: Shape = ButtonDefaults.shape, colors: androidx.compose.material3.ButtonColors = ButtonDefaults.buttonColors(),
    contentPadding: PaddingValues = ButtonDefaults.ContentPadding,
    cue: WorkspaceCue? = WorkspaceCue.ACCEPT, content: @Composable RowScope.() -> Unit
) {
    val input = remember { MutableInteractionSource() }
    androidx.compose.material3.Button(onClick = workspaceSoundAction(cue, onClick),
        modifier = modifier.workspacePressFeedback(input), enabled = enabled, shape = shape, colors = colors,
        contentPadding = contentPadding, interactionSource = input, content = content)
}

@Composable
internal fun FeedbackMaterialOutlinedButton(
    onClick: () -> Unit, modifier: Modifier = Modifier, enabled: Boolean = true,
    shape: Shape = ButtonDefaults.shape, colors: androidx.compose.material3.ButtonColors = ButtonDefaults.outlinedButtonColors(),
    contentPadding: PaddingValues = ButtonDefaults.ContentPadding,
    cue: WorkspaceCue? = WorkspaceCue.KEY, content: @Composable RowScope.() -> Unit
) {
    val input = remember { MutableInteractionSource() }
    androidx.compose.material3.OutlinedButton(onClick = workspaceSoundAction(cue, onClick),
        modifier = modifier.workspacePressFeedback(input), enabled = enabled, shape = shape, colors = colors,
        contentPadding = contentPadding, interactionSource = input, content = content)
}

@Composable
internal fun DropdownMenuItem(
    text: @Composable () -> Unit, onClick: () -> Unit, modifier: Modifier = Modifier,
    leadingIcon: @Composable (() -> Unit)? = null, trailingIcon: @Composable (() -> Unit)? = null,
    enabled: Boolean = true,
    cue: WorkspaceCue? = WorkspaceCue.KEY
) = androidx.compose.material3.DropdownMenuItem(text, workspaceSoundAction(cue, onClick),
    modifier = modifier, leadingIcon = leadingIcon, trailingIcon = trailingIcon, enabled = enabled)

@Composable
internal fun Checkbox(checked: Boolean, onCheckedChange: ((Boolean) -> Unit)?, modifier: Modifier = Modifier,
    enabled: Boolean = true, colors: androidx.compose.material3.CheckboxColors = androidx.compose.material3.CheckboxDefaults.colors()
) {
    val play = LocalWorkspaceCue.current
    androidx.compose.material3.Checkbox(checked, onCheckedChange?.let { action ->
        { next -> play(if (next) WorkspaceCue.MARK else WorkspaceCue.UNMARK); action(next) }
    }, modifier = modifier, enabled = enabled, colors = colors)
}
