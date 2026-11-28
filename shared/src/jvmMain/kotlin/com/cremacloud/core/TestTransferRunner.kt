package com.cremacloud.core

fun main(args: Array<String>) {
    if (args.size < 2) {
        println("Uso: TestTransferRunner <IP> <RUTA_ARCHIVO> [PUERTO]")
        return
    }
    val ip = args[0]
    val file = java.io.File(args[1])
    val port = if (args.size > 2) args[2].toInt() else 8080

    println("Enviando ${file.name} a $ip:$port …")
    val ok = sendFileToAndroid(ip, port, file)
    if (ok) {
        println("✅ Envío completado")
    } else {
        println("❌ Error al enviar")
    }
}
