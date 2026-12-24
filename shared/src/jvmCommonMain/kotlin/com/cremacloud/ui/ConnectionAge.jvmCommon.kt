package com.cremacloud.ui
import java.time.Instant
internal actual fun connectionAgeSeconds(verifiedAt:String):Long?=runCatching{
    val start=Instant.parse(verifiedAt)
    val now=Instant.now()
    if(now.isBefore(start))null else java.time.Duration.between(start,now).seconds
}.getOrNull()
