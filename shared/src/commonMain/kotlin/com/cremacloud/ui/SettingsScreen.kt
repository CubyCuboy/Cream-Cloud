package com.cremacloud.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/**
 * Pantalla de Ajustes: selección de tema y estilo de botones,
 * con una vista previa local y guardado al salir.
 */
internal val CREAM_CLOUD_VERSION: String
    get() = com.cremacloud.updates.runningAppVersion() ?: "Sin determinar"

@Composable
fun SettingsScreen(
    viewModel: CremaCloudViewModel,
    launcherIconSettings: (@Composable () -> Unit)? = null
) {
    val savedTheme by viewModel.currentTheme.collectAsState()
    val savedStyle by viewModel.buttonStyle.collectAsState()
    var themeDraft by rememberSaveable { mutableStateOf(savedTheme.storageValue) }
    var styleDraft by rememberSaveable { mutableStateOf(savedStyle.storageValue) }
    val currentTheme = CremaAppTheme.fromStored(themeDraft)
    val currentButtonStyle = ButtonStyle.fromStored(styleDraft)
    DisposableEffect(viewModel) {
        onDispose {
            viewModel.applyAppearance(CremaAppTheme.fromStored(themeDraft), ButtonStyle.fromStored(styleDraft))
        }
    }
    BoxWithConstraints(Modifier.fillMaxSize()) {
        val wide = maxWidth >= 840.dp
        Column(Modifier.fillMaxSize().padding(horizontal = 4.dp, vertical = 6.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)) {
            AppearanceSample(currentTheme, currentButtonStyle)
            Column(
                modifier = Modifier.fillMaxWidth().weight(1f).verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(12.dp)
            ) {
            Text("La app aplica el cambio al salir.",
                style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
            launcherIconSettings?.let { controls -> SettingsCard("Icono de CreamCloud") { controls() } }
            SettingsCard("Estilo de botones") {
                ButtonStyle.entries.forEach { style ->
                    StyleOptionCard(
                        style = style,
                        selected = style == currentButtonStyle,
                        onClick = { styleDraft = style.storageValue }
                    )
                }
            }
            SettingsCard("Tema de color") {
                if (wide) {
                    CremaAppTheme.entries.chunked(2).forEach { row ->
                        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                            row.forEach { theme ->
                                Box(Modifier.weight(1f)) {
                                    ThemeOptionCard(
                                        theme = theme,
                                        selected = theme == currentTheme,
                                        onClick = { themeDraft = theme.storageValue }
                                    )
                                }
                            }
                            if (row.size == 1) Spacer(Modifier.weight(1f))
                        }
                    }
                } else {
                    CremaAppTheme.entries.forEach { theme ->
                        ThemeOptionCard(
                            theme = theme,
                            selected = theme == currentTheme,
                            onClick = { themeDraft = theme.storageValue }
                        )
                    }
                }
            }
        }
    }
}
    }

/** Only this sample consumes the draft theme. The controls and app shell keep their saved theme. */
@Composable
internal fun AppearanceSample(theme: CremaAppTheme, style: ButtonStyle) {
    CremaAppTheme(theme = theme, buttonStyle = style) {
        val colors = MaterialTheme.colorScheme
        val shape = RoundedCornerShape(18.dp)
        GlassSurface(
            modifier = Modifier.fillMaxWidth(),
            shape = shape,
            containerColor = colors.surface,
            borderColor = colors.outlineVariant,
            elevation = 5.dp,
            effectTint = colors.primary
        ) {
            Column(Modifier.fillMaxWidth().padding(horizontal = 13.dp, vertical = 10.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Column(Modifier.weight(1f)) {
                        Text("Vista previa", color = colors.onSurface, style = MaterialTheme.typography.titleSmall)
                        Text("${theme.displayName} · ${style.displayName}", color = colors.onSurfaceVariant,
                            style = MaterialTheme.typography.bodySmall)
                    }
                    Row {
                        ThemeSwatch(colors.primary)
                        ThemeSwatch(colors.secondary)
                    }
                }
                GlassSurface(
                    modifier = Modifier.fillMaxWidth(), shape = RoundedCornerShape(10.dp),
                    containerColor = colors.primaryContainer, borderColor = colors.primary.copy(alpha = .7f),
                    elevation = 2.dp, effectTint = colors.primary
                ) {
                    Text("Así se verán los controles", Modifier.padding(horizontal = 11.dp, vertical = 7.dp),
                        color = colors.onPrimaryContainer, style = MaterialTheme.typography.labelMedium)
                }
            }
        }
    }
}

@Composable
internal fun ThemeOptionCard(
    theme: CremaAppTheme,
    selected: Boolean,
    onClick: () -> Unit
) {
    val scheme = theme.colorScheme()
    val shape = RoundedCornerShape(20.dp)

    GlassSurface(
        modifier = Modifier
            .fillMaxWidth()
            .clip(shape)
            .selectable(selected = selected, role = Role.RadioButton, onClick = onClick),
        shape = shape,
        containerColor = if (selected) {
            scheme.primaryContainer.copy(alpha = 0.55f)
        } else {
            MaterialTheme.colorScheme.surface.copy(alpha = 0.55f)
        },
        borderColor = if (selected) scheme.primary else MaterialTheme.colorScheme.outlineVariant
    ) {
        Row(
            modifier = Modifier.padding(horizontal = 14.dp, vertical = 14.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                ThemeSwatch(color = scheme.primary)
                ThemeSwatch(color = scheme.secondary)
                ThemeSwatch(color = scheme.tertiary)
                ThemeSwatch(color = scheme.background)
            }

            Spacer(Modifier.width(14.dp))

            Column(Modifier.weight(1f)) {
                Text(
                    text = theme.displayName,
                    style = MaterialTheme.typography.bodyLarge,
                    fontWeight = FontWeight.SemiBold
                )
                Text(
                    text = theme.modeLabel,
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }

            SelectionIndicator(selected = selected, color = scheme.primary)
        }
    }
}

@Composable
internal fun StyleOptionCard(
    style: ButtonStyle,
    selected: Boolean,
    onClick: () -> Unit
) {
    val shape = RoundedCornerShape(20.dp)
    val primary = MaterialTheme.colorScheme.primary

    GlassSurface(
        modifier = Modifier
            .fillMaxWidth()
            .clip(shape)
            .selectable(selected = selected, role = Role.RadioButton, onClick = onClick),
        shape = shape,
        containerColor = if (selected) {
            primary.copy(alpha = 0.18f)
        } else {
            MaterialTheme.colorScheme.surface.copy(alpha = 0.55f)
        },
        borderColor = if (selected) primary else MaterialTheme.colorScheme.outlineVariant
    ) {
        Column(Modifier.padding(14.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(
                        text = style.displayName,
                        style = MaterialTheme.typography.bodyLarge,
                        fontWeight = FontWeight.SemiBold
                    )
                    Text(
                        text = when (style) {
                            ButtonStyle.SOLIDO -> "Relleno, opaco y plano."
                            ButtonStyle.FRUTIGER -> "Glass: transparencias, brillos y sombras."
                        },
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                }
                SelectionIndicator(selected = selected, color = primary)
            }

            Spacer(Modifier.height(12.dp))

            CompositionLocalProvider(LocalButtonStyle provides style) {
                Button(onClick = {}, modifier = Modifier.fillMaxWidth()) {
                    Text("Vista previa")
                }
            }
        }
    }
}

@Composable
private fun SelectionIndicator(selected: Boolean, color: Color) {
    if (selected) {
        Box(
            modifier = Modifier
                .size(26.dp)
                .clip(RoundedCornerShape(13.dp))
                .background(color),
            contentAlignment = Alignment.Center
        ) {
            Text(
                text = "✓",
                color = Color.White,
                fontSize = 14.sp,
                fontWeight = FontWeight.Bold
            )
        }
    } else {
        Box(
            modifier = Modifier
                .size(26.dp)
                .clip(RoundedCornerShape(13.dp))
                .background(MaterialTheme.colorScheme.surfaceVariant)
        )
    }
}

@Composable
private fun ThemeSwatch(color: Color) {
    Box(
        modifier = Modifier
            .padding(end = 6.dp)
            .size(30.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(color)
    )
}
