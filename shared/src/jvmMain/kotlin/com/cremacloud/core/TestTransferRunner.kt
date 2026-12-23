package com.cremacloud.core

fun main(args: Array<String>) {
    if (args.size < 2) {
        println(tr("desktop_cli_usage"))
        return
    }
    val ip = args[0]
    val file = java.io.File(args[1])
    val port = if (args.size > 2) args[2].toInt() else 8080

    println(tr("desktop_cli_send", file.name, ip, port))
    val ok = sendFileToAndroid(ip, port, file)
    if (ok) {
        println(tr("desktop_cli_done"))
    } else {
        println(tr("desktop_cli_failed"))
    }
}
