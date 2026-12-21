package com.cremacloud.testtransfer

import kotlinx.coroutines.flow.StateFlow

internal expect object TransferHistory {
    val records: StateFlow<List<TransferredFileRecord>>
    suspend fun restore(scanLegacy: suspend () -> List<TransferredFileRecord>)
    suspend fun record(record: TransferredFileRecord)
}
