package com.cremacloud

import android.content.ComponentName
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import android.util.TypedValue
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.unit.dp

private enum class LauncherIcon(val label: String, val drawable: Int) {
    Blue("Azul", R.drawable.cream_icon_blue),
    Coffee("Café", R.drawable.cream_icon_coffee),
    Yellow("Amarillo", R.drawable.cream_icon_yellow),
    Green("Verde", R.drawable.cream_icon_green),
    Red("Rojo", R.drawable.cream_icon_red);

    fun component(context: Context) = ComponentName(context.packageName, "com.cremacloud.Launcher$name")
}

@Composable
internal fun LauncherIconSettings() {
    val context = LocalContext.current.applicationContext
    val available = remember(context) {
        LauncherIcon.entries.filter { icon ->
            val resources = context.resources
            val value = TypedValue()
            resources.getValue(icon.drawable, value, true)
            value.string?.endsWith("/${resources.getResourceEntryName(icon.drawable)}.png") == true
        }
    }
    if (available.isEmpty()) return
    val manager = context.packageManager
    var selected by remember(context) {
        mutableStateOf(LauncherIcon.entries.firstOrNull {
            manager.getComponentEnabledSetting(it.component(context)) == PackageManager.COMPONENT_ENABLED_STATE_ENABLED
        } ?: LauncherIcon.Blue)
    }
    var failed by remember { mutableStateOf(false) }
    Card(modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp)) {
            Text("Icono de la app", style = MaterialTheme.typography.titleMedium)
            Text("Elige el color del icono de inicio.", style = MaterialTheme.typography.bodyMedium)
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                for (icon in (available + LauncherIcon.Blue).distinct()) {
                    FilterChip(
                        selected = selected == icon,
                        onClick = {
                            failed = runCatching { changeLauncherIcon(context, icon) }.isFailure
                            if (!failed) selected = icon
                        },
                        label = { Text(icon.label) },
                        leadingIcon = {
                            if (icon in available) {
                                Image(painterResource(icon.drawable), null, Modifier.size(24.dp))
                            }
                        }
                    )
                }
            }
            if (failed) Text("No se pudo cambiar el icono.", color = MaterialTheme.colorScheme.error)
        }
    }
}

private fun changeLauncherIcon(context: Context, selected: LauncherIcon) {
    val manager = context.packageManager
    val ordered = listOf(selected) + LauncherIcon.entries.filter { it != selected }
    val changes = ordered.mapNotNull { icon ->
        val component = icon.component(context)
        val state = if (icon == selected) PackageManager.COMPONENT_ENABLED_STATE_ENABLED
                    else PackageManager.COMPONENT_ENABLED_STATE_DISABLED
        val current = manager.getComponentEnabledSetting(component)
        val effective = if (current == PackageManager.COMPONENT_ENABLED_STATE_DEFAULT) {
            if (icon == LauncherIcon.Blue) PackageManager.COMPONENT_ENABLED_STATE_ENABLED
            else PackageManager.COMPONENT_ENABLED_STATE_DISABLED
        } else current
        if (effective == state) null else component to state
    }
    if (changes.isEmpty()) return
    if (Build.VERSION.SDK_INT >= 33) {
        manager.setComponentEnabledSettings(changes.map { (component, state) ->
            PackageManager.ComponentEnabledSetting(component, state, PackageManager.DONT_KILL_APP)
        })
    } else {
        for ((component, state) in changes) {
            manager.setComponentEnabledSetting(component, state, PackageManager.DONT_KILL_APP)
        }
    }
}
