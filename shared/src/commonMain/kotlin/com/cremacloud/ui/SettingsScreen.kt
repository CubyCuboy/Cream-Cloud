package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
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
import androidx.compose.runtime.rememberCoroutineScope
import kotlinx.coroutines.launch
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
 * con una vista previa y aplicacion inmediata de los cambios.
 */
internal val CREAM_CLOUD_VERSION: String
    get() = com.cremacloud.updates.runningAppVersion() ?: tr("ui_sin_determinar_c4bad11b")

@Composable
fun SettingsScreen(
    viewModel: CremaCloudViewModel,
    launcherIconSettings: (@Composable () -> Unit)? = null
) {
    val currentTheme by viewModel.currentTheme.collectAsState()
    val currentButtonStyle by viewModel.buttonStyle.collectAsState()
    val appearanceMode by viewModel.appearanceMode.collectAsState()
    val decoration by decorationPreferences.collectAsState(DecorationPrefs())
    val scope=rememberCoroutineScope()
    BoxWithConstraints(Modifier.fillMaxSize()) {
        val wide = maxWidth >= 840.dp
        Column(Modifier.fillMaxSize().padding(horizontal = 4.dp, vertical = 6.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)) {
            AppearanceSample(currentTheme, currentButtonStyle, appearanceMode)
            Column(
                modifier = Modifier.fillMaxWidth().weight(1f).verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(12.dp)
            ) {
            UnifiedSettingsPanel {
            Text(tr("appearance_live"),
                style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
            launcherIconSettings?.let { controls -> SettingsCard(tr("ui_icono_de_creamcloud_09833693")) { controls() } }
            SettingsCard(tr("appearance_mode_title")) {
                AppearanceModeSelector(appearanceMode) { selected ->
                    viewModel.applyAppearance(currentTheme, currentButtonStyle, selected)
                }
            }
            SettingsCard(tr("ui_estilo_de_botones_6fb08147")) {
                ButtonStyle.entries.forEach { style ->
                    StyleOptionCard(
                        style = style,
                        selected = style == currentButtonStyle,
                        onClick = { viewModel.applyAppearance(currentTheme, style, appearanceMode) }
                    )
                }
            }
            SettingsCard(tr("ui_tema_de_color_cad0c0d3")) {
                if (wide) {
                    CremaAppTheme.entries.chunked(2).forEach { row ->
                        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                            row.forEach { theme ->
                                Box(Modifier.weight(1f)) {
                                    ThemeOptionCard(
                                        theme = theme,
                                        selected = theme == currentTheme,
                                        appearanceMode = appearanceMode,
                            onClick = { viewModel.applyAppearance(theme, currentButtonStyle, appearanceMode) }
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
                            appearanceMode = appearanceMode,
                            onClick = { viewModel.applyAppearance(theme, currentButtonStyle, appearanceMode) }
                        )
                    }
                }
            }
            DecorationPicker(decoration) { value -> scope.launch { persistDecoration(value) } }
            }
        }
    }
}
    }

/** Preview of the chosen palette, material and brightness. */
@Composable
internal fun AppearanceSample(theme: CremaAppTheme, style: ButtonStyle, mode: AppearanceMode = AppearanceMode.SYSTEM) {
    CremaAppTheme(theme = theme, buttonStyle = style, appearanceMode = mode) {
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
                        Text(tr("ui_vista_previa_4329325f"), color = colors.onSurface, style = MaterialTheme.typography.titleSmall)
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
                    Text(tr("ui_asi_se_veran_los_18dd1028"), Modifier.padding(horizontal = 11.dp, vertical = 7.dp),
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
    appearanceMode: AppearanceMode = AppearanceMode.SYSTEM,
    onClick: () -> Unit
) {
    val scheme = theme.colorScheme(appearanceMode.isDark(isSystemInDarkTheme()))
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
                    fontWeight = FontWeight.SemiBold,
                    color = if (selected) scheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurface
                )
                Text(
                    text = appearanceMode.displayName,
                    style = MaterialTheme.typography.bodySmall,
                    color = if (selected) scheme.onPrimaryContainer else MaterialTheme.colorScheme.onSurfaceVariant
                )
            }

            SelectionIndicator(selected = selected, color = scheme.primary)
        }
    }
}

/** Compact radio row reused by first run, with the same live brightness choices. */
@Composable
internal fun AppearanceModeSelector(mode: AppearanceMode, onSelect: (AppearanceMode) -> Unit) {
    val scheme = MaterialTheme.colorScheme
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(7.dp)) {
        AppearanceMode.entries.forEach { candidate ->
            val selected = candidate == mode
            val shape = RoundedCornerShape(12.dp)
            GlassSurface(
                modifier = Modifier.weight(1f)
                    .clip(shape).selectable(selected = selected, role = Role.RadioButton,
                        onClick = { onSelect(candidate) }),
                shape = shape,
                containerColor = if (selected) scheme.primaryContainer else scheme.surface,
                borderColor = if (selected) scheme.primary else scheme.outlineVariant,
                elevation = 3.dp,
                effectTint = scheme.primary
            ) {
                Box(Modifier.fillMaxWidth().padding(horizontal = 6.dp, vertical = 13.dp),
                    contentAlignment = Alignment.Center) {
                    Text(candidate.displayName,
                        color = if (selected) scheme.onPrimaryContainer else scheme.onSurface,
                        style = MaterialTheme.typography.labelLarge,
                        fontWeight = if (selected) FontWeight.Bold else FontWeight.Normal)
                }
            }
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
                            ButtonStyle.SOLIDO -> tr("ui_relleno_opaco_y_plano_6ea5e490")
                            ButtonStyle.FRUTIGER -> tr("ui_glass_transparencias_brillos_y_25c57d66")
                            ButtonStyle.RETRO -> tr("decor_retro_detail")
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
                    Text(tr("ui_vista_previa_4329325f"))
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
                color = themeInk(color),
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
