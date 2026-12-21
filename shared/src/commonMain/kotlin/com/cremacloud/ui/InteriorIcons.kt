package com.cremacloud.ui

import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Box
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.painter.Painter
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import cremacloud.shared.generated.resources.*
import org.jetbrains.compose.resources.DrawableResource
import org.jetbrains.compose.resources.painterResource

internal enum class InteriorIcon(val resource: DrawableResource) {
    AJUSTES(Res.drawable.cc_ajustes),
    APP(Res.drawable.cc_app),
    ARCHIVOS(Res.drawable.cc_archivos),
    ATRAS(Res.drawable.cc_atras),
    AVISOS(Res.drawable.cc_avisos),
    BIBLIOTECA(Res.drawable.cc_biblioteca),
    BUSCAR(Res.drawable.cc_buscar),
    CELULAR(Res.drawable.cc_celular),
    CONFIRMAR(Res.drawable.cc_confirmar),
    COPIAR(Res.drawable.cc_copiar),
    CUENTA(Res.drawable.cc_cuenta),
    DETENER(Res.drawable.cc_detener),
    ENVIADOS(Res.drawable.cc_enviados),
    EXPANDIR(Res.drawable.cc_expandir),
    GALERIA(Res.drawable.cc_galeria),
    GOOGLE_DRIVE(Res.drawable.cc_google_drive),
    INFO(Res.drawable.cc_info),
    INICIO(Res.drawable.cc_inicio),
    LAN(Res.drawable.cc_lan),
    LAPIZ(Res.drawable.cc_lapiz),
    NUBE(Res.drawable.cc_nube),
    PAPELERA(Res.drawable.cc_papelera),
    PARTIDAS(Res.drawable.cc_partidas),
    PC(Res.drawable.cc_pc),
    RECIBIDOS(Res.drawable.cc_recibidos),
    RED(Res.drawable.cc_red),
    REPRODUCIR(Res.drawable.cc_reproducir),
    RESPALDO(Res.drawable.cc_respaldo),
    RESTAURAR(Res.drawable.cc_restaurar),
    SD(Res.drawable.cc_sd),
    SENAL(Res.drawable.cc_senal),
    SERVIDOR(Res.drawable.cc_servidor),
    TABLET(Res.drawable.cc_tablet),
    TRANSFERENCIAS(Res.drawable.cc_transferencias),
    USB(Res.drawable.cc_usb),
    VIDEO(Res.drawable.cc_video),
    WIIU_BASE(Res.drawable.cc_wiiu_base),
    WIIU_U(Res.drawable.cc_wiiu_u)
}

@Composable
internal fun InteriorGlyph(icon: InteriorIcon, modifier: Modifier, tint: Color? = null) {
    Image(painterResource(icon.resource), contentDescription = null, modifier = modifier,
        colorFilter = tint?.let { ColorFilter.tint(it) })
}

@Composable
internal fun WiiUWordmark(modifier: Modifier, tint: Color) {
    Box(modifier) {
        InteriorGlyph(InteriorIcon.WIIU_BASE, Modifier.matchParentSize(), tint)
        InteriorGlyph(InteriorIcon.WIIU_U, Modifier.matchParentSize())
    }
}
