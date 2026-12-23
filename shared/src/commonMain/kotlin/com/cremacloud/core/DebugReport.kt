package com.cremacloud.core

/** Passive reports only. The storage directory comes from structured and
 * cross-checked data, never from a sender-provided path. */
private val debugName = Regex("""CCDebug-(\d{4})-(\d{2})-(\d{2})-(\d{6})-\d{1,10}\.txt""")
internal fun debugReportDay(name: String, data: ByteArray): String? {
    if (data.size !in 40..65536) return null
    val m = debugName.matchEntire(name) ?: return null
    val head = data.decodeToString(0, minOf(data.size, 96)).lineSequence().take(3).toList()
    if (head.size < 3 || head[0] != "CreamCloud-Debug/1" || !head[1].startsWith("session_utc=") || !head[2].startsWith("records=")) return null
    val epoch = head[1].substringAfter('=').toLongOrNull()?.takeIf { it in 1L..253402300799L } ?: return null
    val count = head[2].substringAfter('=').toIntOrNull() ?: return null
    if (count !in 1..192) return null
    val year = m.groupValues[1].toInt();val month=m.groupValues[2].toInt();val day=m.groupValues[3].toInt()
    val leap = year%4==0 && (year%100!=0 || year%400==0)
    val lengths = intArrayOf(31,if(leap)29 else 28,31,30,31,30,31,31,30,31,30,31)
    if (month !in 1..12 || day !in 1..lengths[month-1] || year !in 1970..9999) return null
    fun years(y:Int):Long = 365L*y + y/4-y/100+y/400
    val days = years(year-1)-years(1969)+lengths.take(month-1).sum()+day-1
    val clock = m.groupValues[4]; val h=clock.take(2).toInt();val n=clock.substring(2,4).toInt();val s=clock.takeLast(2).toInt()
    if(h>23||n>59||s>59||days*86400+h*3600+n*60+s!=epoch)return null
    return name.substring(8,18)
}

