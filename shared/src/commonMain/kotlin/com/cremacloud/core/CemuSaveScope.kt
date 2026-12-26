package com.cremacloud.core

/** Never use a bare persistent ID as a cross-emulator account identity. */
internal fun CemuInstall.favoriteScopeId():String =
    if(rootId.isBlank()) "" else "emulator:${emulator.name}:$rootId"

internal const val ALL_LOCAL_PROFILES = "@all-registered-profiles"

/** Only real registered profiles with a save may enter the all-profiles choice.
 * Orphan folders are still visible in inventory but never silently bundled. */
internal fun CemuInstall.profilesWithSaves(game:CemuTitle?=null):List<CemuProfile> {
    val usable=if(game!=null)game.saves.toSet() else titles.flatMap { it.saves }.toSet()
    return profiles.groupBy { it.id }.values.mapNotNull { same ->
        same.singleOrNull()?.takeIf { it.id!="common" && it.id in usable }
    }.sortedBy { it.id }
}

internal fun localSaveScope(selection:String?, profiles:List<CemuProfile>, sharedOnly:Boolean=false):Set<String> =
    when(selection) {
        ALL_LOCAL_PROFILES -> profiles.takeIf { it.size>1 }?.mapTo(linkedSetOf()) { it.id }.orEmpty()
        "common" -> if(sharedOnly)setOf("common")else emptySet()
        else -> profiles.singleOrNull { it.id==selection }?.let { setOf(it.id) }.orEmpty()
    }
