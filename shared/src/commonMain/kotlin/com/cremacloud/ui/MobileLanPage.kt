package com.cremacloud.ui

import com.cremacloud.core.tr

import com.cremacloud.core.WorkspaceCue

import com.cremacloud.WorkspaceTransferShortcut

import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import com.cremacloud.ui.FeedbackMaterialTextButton as TextButton
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.cremacloud.core.DeviceType
import com.cremacloud.core.DiscoveredServer
import com.cremacloud.core.PlatformBackHandler
import com.cremacloud.core.LocalServerState
import androidx.compose.ui.platform.testTag
import com.cremacloud.core.VerifiedPeer

internal fun activeLanProbeTarget(client: ClientUiState): String? =
    client.targetAddress.trim().takeIf {
        it.isNotEmpty() && !isUsbConnectionTarget(it) && client.canTransferFiles
    }

internal sealed interface LanProbeResult {
    data class Measured(val milliseconds: Long) : LanProbeResult
    data object NoResponse : LanProbeResult
    data object Unavailable : LanProbeResult
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun LanPage(
    localName: String,
    localType: DeviceType,
    client: ClientUiState,
    server: LocalServerState,
    lan: LanConnectionSnapshot,
    actions: LanConnectionActions,
    onBack: () -> Unit,
    onTransfer: () -> Unit,
    onDisconnect: ((LanBranch) -> Unit)? = null,
    diagnostics: (@Composable () -> Unit)? = null
) {
    val searchOpen = lan.searchOpen
    var manual by remember { mutableStateOf(false) }
    val branches = lan.linked
    fun closeSearch() = actions.cancelDiscovery()
    PlatformBackHandler(enabled = searchOpen) { closeSearch() }
    val showLanAddresses by showLanAddressesPreference.collectAsState(initial = false)
    val map = remember(branches, searchOpen, lan.found) {
        val pending = if (searchOpen) lan.found.asSequence()
            .filterNot { isUsbConnectionTarget(it.baseUrl) }
            .distinctBy { it.baseUrl }
            .filterNot { candidate -> branches.any { it.endpoint == candidate.baseUrl || it.displayAddress == candidate.host } }
            .map { found -> LanBranch("discovery:${found.baseUrl}", found.deviceType.displayName(found.deviceName),
                found.deviceType, null, found.host, found) }.toList()
        else emptyList()
        branches + pending
    }
    val statement = server.lastError ?: client.statusBanner.takeIf {
        searchOpen || client.isSending || client.isErrorBanner
    }
    CompositionLocalProvider(LocalShowLanAddresses provides showLanAddresses) {
        val controls: @Composable () -> Unit = {
            val colors = MaterialTheme.colorScheme
            Column(Modifier.fillMaxWidth().testTag("lan-controls"), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text(tr("ui_red_local_c9878d5a"), style = MaterialTheme.typography.labelSmall, color = colors.onSurfaceVariant)
                Text(tr("ui_servidor_y_conexiones_1afc63c6"), style = MaterialTheme.typography.titleMedium)
                androidx.compose.animation.AnimatedContent(targetState = server.isRunning, label = tr("ui_rol_lan_f4656fa2")) { isServer ->
                    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        Text(if (isServer) tr("ui_este_equipo_actua_como_a2365325") else tr("ui_este_equipo_esta_en_a9962d53"),
                            style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
                        androidx.compose.material3.Surface(
                            shape = androidx.compose.foundation.shape.RoundedCornerShape(7.dp),
                            color = if (isServer) colors.tertiaryContainer else colors.secondaryContainer,
                            contentColor = if (isServer) colors.onTertiaryContainer else colors.onSecondaryContainer
                        ) {
                            Row(Modifier.padding(horizontal = 7.dp, vertical = 3.dp),
                                horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
                                InteriorGlyph(InteriorIcon.SERVIDOR, Modifier.size(12.dp), androidx.compose.material3.LocalContentColor.current)
                                Text(if (isServer) tr("ui_servidor_07728991") else tr("ui_cliente_c5c7d5ee"), style = MaterialTheme.typography.labelSmall)
                            }
                        }
                    }
                }
                val serverName = if (server.isRunning) tr("ui_detener_servidor_db00b7d1") else tr("ui_iniciar_servidor_31babc63")
                val serverGlyph = if (server.isRunning) InteriorIcon.DETENER else InteriorIcon.SERVIDOR
                val searchCaption = when {
                    client.isDiscovering -> tr("ui_buscando_9870b9e5")
                    searchOpen -> tr("ui_buscar_otra_vez_a8439119")
                    else -> tr("ui_buscar_dispositivos_63721f21")
                }
                val waiting = client.isSending || client.isDiscovering
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    val action: Modifier = if (localType.isAndroid) Modifier.weight(1f) else Modifier
                    val pad = PaddingValues(horizontal = if (localType.isAndroid) 5.dp else 12.dp)
                    FeedbackMaterialButton(
                        cue = if (server.isRunning) WorkspaceCue.DISCONNECT else WorkspaceCue.START, onClick = actions.toggleServer, modifier = action, enabled = !client.isSending, contentPadding = pad,
                        shape = androidx.compose.foundation.shape.RoundedCornerShape(10.dp)
                    ) { LanActionLabel(serverGlyph, serverName) }
                    FeedbackMaterialOutlinedButton(
                        cue = WorkspaceCue.SEARCH, onClick = actions.discover, modifier = action, enabled = !waiting, contentPadding = pad,
                        shape = androidx.compose.foundation.shape.RoundedCornerShape(10.dp)
                    ) { LanActionLabel(InteriorIcon.BUSCAR, searchCaption) }
                    if (!localType.isAndroid) LanIpControl(enabled = !waiting, onClick = { manual = true })
                }
                if (localType.isAndroid) LanIpControl(enabled = !waiting, onClick = { manual = true }, modifier = Modifier.fillMaxWidth())
            }
        }
        val network: @Composable () -> Unit = {
            Box(Modifier.fillMaxWidth().testTag("lan-network")) {
                LanTopology(localName, localType, map, lan.checks, actions.probeMany, actions.cancelProbes, heading = tr("ui_equipos_conectados_c7ef9c12"),
                    status = statement?.let { if (showLanAddresses) it else hideLanAddresses(it) },
                    connecting = client.isSending, server = server.isRunning,
                    localAddress = server.localAddresses.firstOrNull(), onDisconnect = onDisconnect,
                    onConnectFound = { found -> if (!client.isSending) actions.connectFound(found) })
            }
        }
        Column(
            Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(start = 4.dp, end = 4.dp, top = 18.dp, bottom = 13.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            WorkspaceSectionHeader(tr("ui_conexion_lan_e08d1d99"), tr("ui_vincula_equipos_y_revisa_50fbacc1"),
                InteriorIcon.LAN, onBack = onBack)
            val colors = MaterialTheme.colorScheme
            androidx.compose.material3.Surface(
                Modifier.fillMaxWidth(),
                shape = androidx.compose.foundation.shape.RoundedCornerShape(17.dp),
                color = colors.surface,
                contentColor = colors.onSurface,
                border = androidx.compose.foundation.BorderStroke(1.dp, colors.outlineVariant)
            ) {
                Column(Modifier.padding(if (localType.isAndroid) 9.dp else 15.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    controls()
                    HorizontalDivider(color = colors.outlineVariant)
                    network()
                    androidx.compose.animation.AnimatedVisibility(visible = searchOpen) {
                        androidx.compose.material3.Surface(
                            shape = androidx.compose.foundation.shape.RoundedCornerShape(11.dp),
                            color = colors.secondaryContainer, contentColor = colors.onSecondaryContainer
                        ) {
                            Column(Modifier.fillMaxWidth().padding(horizontal = 9.dp, vertical = 5.dp)) {
                                if (client.isDiscovering) LinearProgressIndicator(Modifier.fillMaxWidth().padding(top = 3.dp))
                                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically,
                                    horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                                    Text(when {
                                        client.isDiscovering -> tr("ui_buscando_dispositivos_fff30dec")
                                        map.none { it.discovered != null } -> tr("ui_no_se_encontraron_equipos_45e81294")
                                        else -> tr("ui_equipos_disponibles_dfd8b432", map.count { it.discovered != null })
                                    }, modifier = Modifier.weight(1f), style = MaterialTheme.typography.bodySmall)
                                    TextButton(cue = WorkspaceCue.BACK, onClick = ::closeSearch) { Text(tr("ui_cerrar_busqueda_26202a1a")) }
                                }
                            }
                        }
                    }
                }
            }
            diagnostics?.invoke()
            WorkspaceTransferShortcut(onTransfer)
        }
    }
    if (manual) LanManualIpDialog({ manual = false }, actions.connect)
}

@Composable
private fun LanActionLabel(icon: InteriorIcon, caption: String) {
    Row(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalAlignment = Alignment.CenterVertically) {
        InteriorGlyph(icon, Modifier.size(15.dp), androidx.compose.material3.LocalContentColor.current)
        Text(caption, style = MaterialTheme.typography.labelMedium)
    }
}

@Composable
private fun LanIpControl(enabled: Boolean, onClick: () -> Unit, modifier: Modifier = Modifier) {
    FeedbackMaterialOutlinedButton(cue = WorkspaceCue.OPEN, onClick = onClick, enabled = enabled, modifier = modifier,
        shape = androidx.compose.foundation.shape.RoundedCornerShape(10.dp), contentPadding = PaddingValues(horizontal = 10.dp)) {
        LanActionLabel(InteriorIcon.LAN, tr("ui_conectar_por_ip_f083c823"))
    }
}

internal fun lanManualIpv4(value: String): String? {
    val input = value.trim()
    val parts = input.split(':', limit = 3)
    if (parts.size > 2) return null
    val octets = parts[0].split('.')
    if (octets.size != 4 || octets.any { it.isEmpty() || it.length > 3 || it.any { c -> c !in '0'..'9' } ||
            it.toIntOrNull()?.let { n -> n !in 0..255 } != false }) return null
    val ip = octets.joinToString(".") { it.toInt().toString() }
    if (parts.size == 1) return ip
    val portText = parts[1]
    if (portText.isEmpty() || portText.length > 5 || portText.any { it !in '0'..'9' }) return null
    val port = portText.toIntOrNull()?.takeIf { it in 1..65535 } ?: return null
    return "$ip:$port"
}

@Composable
private fun LanManualIpDialog(onDismiss: () -> Unit, onConnect: (String) -> Unit) {
    var address by remember { mutableStateOf("") }
    var attempted by remember { mutableStateOf(false) }
    val valid = lanManualIpv4(address)
    val submit: () -> Unit = { if (valid == null) attempted = true else { onDismiss(); onConnect(valid) } }
    val colors = MaterialTheme.colorScheme
    androidx.compose.ui.window.Dialog(onDismissRequest = onDismiss) {
        androidx.compose.material3.Surface(
            Modifier.widthIn(max = 400.dp).fillMaxWidth(),
            shape = androidx.compose.foundation.shape.RoundedCornerShape(17.dp),
            color = colors.surface, contentColor = colors.onSurface,
            border = androidx.compose.foundation.BorderStroke(1.dp, colors.outlineVariant)
        ) {
            Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(11.dp)) {
                Text(tr("ui_conexion_manual_678f84c8"), style = MaterialTheme.typography.labelSmall, color = colors.primary)
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                    InteriorGlyph(InteriorIcon.LAN, Modifier.size(21.dp), colors.primary)
                    Text(tr("ui_conectar_por_ip_f083c823"), style = MaterialTheme.typography.titleLarge)
                }
                Text(tr("ui_escribe_la_direccion_ipv_cc3b11ac"),
                    style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
                androidx.compose.material3.OutlinedTextField(
                    value = address, onValueChange = { address = it; attempted = false },
                    label = { Text(tr("ui_direccion_ipv_9b07a721")) }, placeholder = { Text("192.168.1.20") },
                    singleLine = true, isError = attempted && valid == null,
                    supportingText = {
                        if (attempted && valid == null) Text(tr("ui_revisa_la_direccion_ipv_5d5dfc2f"))
                    },
                    modifier = Modifier.fillMaxWidth(),
                    keyboardOptions = androidx.compose.foundation.text.KeyboardOptions(imeAction = androidx.compose.ui.text.input.ImeAction.Go),
                    keyboardActions = androidx.compose.foundation.text.KeyboardActions(onGo = { submit() })
                )
                HorizontalDivider()
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp, Alignment.End)) {
                    FeedbackMaterialOutlinedButton(onClick = onDismiss) { Text(tr("ui_cancelar_c111e0ab")) }
                    FeedbackMaterialButton(cue = WorkspaceCue.START, onClick = submit, enabled = address.isNotBlank()) { Text(tr("ui_vincular_por_ip_062742da")) }
                }
            }
        }
    }
}

internal fun hideLanAddresses(message: String): String =
    message.replace(Regex("""(?<![\d.])(?:\d{1,3}\.){3}\d{1,3}(?::\d+)?(?![\d.])"""), tr("ui_ip_oculta_c476b4d2"))
        .replace(Regex("""\[[0-9a-fA-F:%._-]*:[0-9a-fA-F:%._-]+\](?::\d+)?"""), tr("ui_ip_oculta_c476b4d2"))
