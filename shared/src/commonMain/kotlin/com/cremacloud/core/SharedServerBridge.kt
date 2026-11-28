package com.cremacloud.core

import com.cremacloud.testtransfer.TestTransferClientBridge
import com.cremacloud.testtransfer.createTestTransferClient

/**
 * Referencia única al motor del servidor/local y al cliente de transferencia.
 *
 * Permite que la UI (ViewModel) y el servicio en segundo plano (Android) compartan
 * el mismo motor: si cierras la app pero la conexión sigue activa, el servicio
 * mantiene vivo el proceso y el motor sigue recibiendo datos.
 */
object SharedServerBridge {
    val engine: LocalServerEngine by lazy { createLocalServerEngine() }
    val clientTransport: LocalClientTransport by lazy { createLocalClientTransport() }
    val testTransferClient: TestTransferClientBridge by lazy { createTestTransferClient() }

    /** Último destino (URL base) contra el que el cliente está configurado. */
    @Volatile
    var lastTargetUrl: String = ""
}
