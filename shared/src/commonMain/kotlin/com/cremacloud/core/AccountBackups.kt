package com.cremacloud.core

internal enum class OnlineNetwork(val id: String, val label: String) {
    PRETENDO("pretendo", "Pretendo"),
    PROTARIUM("protarium", "Protarium"),
    BOTH("both", "Pretendo + Protarium");

    companion object {
        fun fromId(id: String?): OnlineNetwork =
            entries.firstOrNull { it.id.equals(id, ignoreCase = true) } ?: BOTH
    }
}

internal data class AccountProfileInfo(val id:String,val name:String,val portrait:ByteArray?=null) {
    val displayName:String get()=displayProfileName(id,name)
    override fun equals(other:Any?):Boolean = other is AccountProfileInfo && id==other.id &&
        name==other.name && (portrait?.contentEquals(other.portrait) ?: (other.portrait==null))
    override fun hashCode():Int = 31*(31*id.hashCode()+name.hashCode())+(portrait?.contentHashCode()?:0)
}

internal data class AccountBackupSummary(
    val backupId: String,
    val title: String,
    val source: String,
    val receivedAt: String,
    val network: OnlineNetwork,
    val profiles: List<AccountProfileInfo>,
    val hasOtp: Boolean,
    val hasSeeprom: Boolean,
    val hasCerts: Boolean,
    val insertedEmulators: List<String>,
    /** Nombre visible de la cuenta (nombre del Mii o del perfil principal). */
    val accountName: String = title,
    /** Bytes de la foto de la cuenta (miiimg), si el respaldo la incluye. */
    val avatar: ByteArray? = null
) {
    // El respaldo trae un ByteArray: equals/hashCode deben compararlo por contenido
    // para que Compose no invalide la lista en cada recomposición.
    override fun equals(other: Any?): Boolean {
        if (this === other) return true
        if (other !is AccountBackupSummary) return false
        return backupId == other.backupId &&
            title == other.title &&
            source == other.source &&
            receivedAt == other.receivedAt &&
            network == other.network &&
            profiles == other.profiles &&
            hasOtp == other.hasOtp &&
            hasSeeprom == other.hasSeeprom &&
            hasCerts == other.hasCerts &&
            insertedEmulators == other.insertedEmulators &&
            accountName == other.accountName &&
            (avatar?.contentEquals(other.avatar) ?: (other.avatar == null))
    }

    override fun hashCode(): Int {
        var result = backupId.hashCode()
        result = 31 * result + title.hashCode()
        result = 31 * result + source.hashCode()
        result = 31 * result + receivedAt.hashCode()
        result = 31 * result + network.hashCode()
        result = 31 * result + profiles.hashCode()
        result = 31 * result + hasOtp.hashCode()
        result = 31 * result + hasSeeprom.hashCode()
        result = 31 * result + hasCerts.hashCode()
        result = 31 * result + insertedEmulators.hashCode()
        result = 31 * result + accountName.hashCode()
        result = 31 * result + (avatar?.contentHashCode() ?: 0)
        return result
    }
}

internal expect object AccountBackups {
    suspend fun importArchive(name: String, bytes: ByteArray): ReceivedBackup
    suspend fun list(): List<AccountBackupSummary>
    suspend fun isAccountArchive(bytes: ByteArray): Boolean
    suspend fun prepareExport(bytes: ByteArray, includeOnline: Boolean): ByteArray
}
