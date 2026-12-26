package com.cremacloud.ui

import androidx.compose.runtime.*
import com.cremacloud.core.tr
import kotlinx.coroutines.delay

internal expect fun connectionAgeSeconds(verifiedAt:String):Long?
@Composable internal fun ConnectionAge(verifiedAt:String?):String? {
    if(verifiedAt==null)return null
    val seconds by produceState(connectionAgeSeconds(verifiedAt),verifiedAt){
        while(true){value=connectionAgeSeconds(verifiedAt);delay(1000)}
    }
    return seconds?.let {
        val hours=it/3600;val minutes=it/60%60;val remainder=it%60
        if(hours>0) tr("lan_connected_age_hours",hours,minutes)
        else tr("lan_connected_age",minutes,remainder)
    }
}
