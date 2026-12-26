package com.cremacloud.ui

import androidx.compose.runtime.*
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringSetPreferencesKey
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch

private val favoriteProfilesKey=stringSetPreferencesKey("favorite_save_profiles_v1")
private const val delimiter="\u001f"
internal fun favoriteProfileEntry(scope:String,id:String,name:String):String? =
    if(scope.isBlank() || id.isBlank() || name.isBlank() || id=="common" ||
        listOf(scope,id,name).any { it.length>512 || it.any(Char::isISOControl) }) null
    else listOf(scope,id,name).joinToString(delimiter)

internal fun matchingFavorite(records:Set<String>,scope:String,profiles:List<Pair<String,String>>):String? =
    profiles.singleOrNull { (id,name) -> favoriteProfileEntry(scope,id,name) in records }?.first

@Composable internal fun rememberFavoriteProfile(scopeId:String, profiles:List<Pair<String,String>>):Pair<String?,(String)->Unit> {
    val coroutine=rememberCoroutineScope()
    val flow=remember { themeDataStore.data.map { it[favoriteProfilesKey].orEmpty() } }
    val records by flow.collectAsState(emptySet())
    val favorite = matchingFavorite(records,scopeId,profiles)
    return favorite to { id ->
        val profile=profiles.singleOrNull { it.first==id }
        val encoded=profile?.let { favoriteProfileEntry(scopeId,it.first,it.second) }
        if(encoded!=null) coroutine.launch {
            themeDataStore.edit { p ->
                val current=p[favoriteProfilesKey].orEmpty()
                val filtered=current.filterNot { it.substringBefore(delimiter)==scopeId }.toSet()
                p[favoriteProfilesKey]=(if(encoded in current) filtered else filtered+encoded).toList().takeLast(40).toSet()
            }
        }
    }
}
