package com.cremacloud.core

internal expect fun fetchExtendedCoverCatalog(system: GameSystem): List<GameTitle>

internal expect fun isCoverCatalogReachable(system: GameSystem): Boolean

private val saveProductCode = Regex(
    "(?i)(?<![A-Z0-9])(?:WUP-[PN]-|RVL-|NTR-|CTR-[PN]-)[A-Z0-9]{4,6}(?![A-Z0-9])"
)
private val saveLeadingCode = Regex("^([A-Z0-9]{4,6})(?:[ _-]|$)")
private val saveTrailingTag = Regex("\\s+(?:\\([^()]+\\)|\\[[^\\[\\]]+\\])$")

internal fun matchSaveCover(filename: String, catalog: List<GameTitle>): GameTitle? {
    val base = filename.substringAfterLast('/').substringAfterLast('\\').substringBeforeLast('.').trim()
    if (base.isBlank()) return null

    fun matchingCode(code: String): List<GameTitle> = catalog.filter { title ->
        GameSeedCatalog.coverCatalogId(title.system, title.titleId) == GameSeedCatalog.coverCatalogId(title.system, code)
    }

    val explicitCode = saveProductCode.find(base)?.value?.uppercase()
    if (explicitCode != null) {
        val system = when {
            explicitCode.startsWith("WUP-") -> GameSystem.WIIU
            explicitCode.startsWith("RVL-") -> GameSystem.WII
            explicitCode.startsWith("NTR-") -> GameSystem.DS
            else -> GameSystem.N3DS
        }
        return matchingCode(explicitCode).firstOrNull { it.system == system }
            ?: GameTitle(explicitCode, explicitCode, system)
    }

    val plainCode = base.takeIf(GameSeedCatalog::looksLikeCode)?.uppercase()
        ?: saveLeadingCode.find(base)?.groupValues?.get(1)
    if (plainCode != null) {
        val byCode = matchingCode(plainCode)
        if (byCode.map { it.system }.distinct().size == 1) return byCode.first()
    }

    fun normalizedName(name: String): String = name.filter(Char::isLetterOrDigit).lowercase()
    val names = setOf(normalizedName(base), normalizedName(base.replace(saveTrailingTag, "")))
    val byName = catalog.filter { normalizedName(it.name) in names }
    return if (byName.map { it.system }.distinct().size == 1) byName.first() else null
}

internal fun parseCoverCatalog(system: GameSystem, text: String): List<GameTitle> =
    text.lineSequence().mapNotNull { line ->
        val id = line.substringBefore('=').trim().uppercase()
        val name = line.substringAfter('=', "").trim()
        // Wii and GameCube share the title database.
        val validId = when (system) {
            GameSystem.WII -> id.length == 6 && !id.startsWith('G')
            else -> id.length in 4..6
        }
        if (!validId || name.isEmpty() || !id.all { it in 'A'..'Z' || it in '0'..'9' }) null
        else GameTitle(id, name, system)
    }.distinctBy { GameSeedCatalog.coverCatalogId(system, it.titleId) }
        .sortedBy { it.name.lowercase() }
        .toList()

/**
 * Catálogo semilla (local) de títulos conocidos de Wii U, Wii, Nintendo DS y 3DS.
 *
 * Permite buscar carátulas por nombre o por código (Title ID de GameTDB) incluso
 * sin conexión.
 */
object GameSeedCatalog {

    private val WIIU = listOf(
        GameTitle("WUP-P-ARDE", "Super Mario 3D World", GameSystem.WIIU),
        GameTitle("WUP-P-AMKE", "Mario Kart 8", GameSystem.WIIU),
        GameTitle("WUP-P-AGME", "Splatoon", GameSystem.WIIU),
        GameTitle("WUP-P-WFUE", "Super Smash Bros. for Wii U", GameSystem.WIIU),
        GameTitle("WUP-P-AMAE", "Super Mario Maker", GameSystem.WIIU),
        GameTitle("WUP-P-ALZE", "The Legend of Zelda: Breath of the Wild", GameSystem.WIIU),
        GameTitle("WUP-P-ARKE", "Donkey Kong Country: Tropical Freeze", GameSystem.WIIU),
        GameTitle("WUP-P-AKBE", "Captain Toad: Treasure Tracker", GameSystem.WIIU),
        GameTitle("WUP-P-AX5E", "Xenoblade Chronicles X", GameSystem.WIIU),
        GameTitle("WUP-P-AYCE", "Yoshi's Woolly World", GameSystem.WIIU),
        GameTitle("WUP-P-AC3E", "Pikmin 3", GameSystem.WIIU),
        GameTitle("WUP-P-BCZE", "The Legend of Zelda: The Wind Waker HD", GameSystem.WIIU),
        GameTitle("WUP-P-AZAE", "The Legend of Zelda: Twilight Princess HD", GameSystem.WIIU),
        GameTitle("WUP-P-ARPE", "New Super Mario Bros. U", GameSystem.WIIU)
    )

    private val WII = listOf(
        GameTitle("RVL-RZDE", "The Legend of Zelda: Twilight Princess", GameSystem.WII),
        GameTitle("RVL-SMNE", "New Super Mario Bros. Wii", GameSystem.WII),
        GameTitle("RVL-RMCE", "Mario Kart Wii", GameSystem.WII),
        GameTitle("RVL-RSBE", "Super Smash Bros. Brawl", GameSystem.WII),
        GameTitle("RVL-RMGE", "Super Mario Galaxy", GameSystem.WII),
        GameTitle("RVL-SB4E", "Super Mario Galaxy 2", GameSystem.WII),
        GameTitle("RVL-SOUE", "The Legend of Zelda: Skyward Sword", GameSystem.WII),
        GameTitle("RVL-SF8E", "Donkey Kong Country Returns", GameSystem.WII),
        GameTitle("RVL-R8PE", "Super Paper Mario", GameSystem.WII),
        GameTitle("RVL-R3ME", "Metroid Prime 3: Corruption", GameSystem.WII)
    )

    private val DS = listOf(
        GameTitle("AMCE", "New Super Mario Bros.", GameSystem.DS),
        GameTitle("ATXE", "Mario & Luigi: Bowser's Inside Story", GameSystem.DS),
        GameTitle("IPKE", "Pokémon HeartGold", GameSystem.DS),
        GameTitle("CPUE", "Pokémon Platinum", GameSystem.DS),
        GameTitle("AZEE", "The Legend of Zelda: Phantom Hourglass", GameSystem.DS),
        GameTitle("A5DJ", "Mario Kart DS", GameSystem.DS),
        GameTitle("C2SE", "Pokémon Black Version", GameSystem.DS),
        GameTitle("IREO", "Pokémon White Version", GameSystem.DS)
    )

    private val N3DS = listOf(
        GameTitle("CTR-P-ASME", "Super Mario 3D Land", GameSystem.N3DS),
        GameTitle("CTR-P-AMKP", "Mario Kart 7", GameSystem.N3DS),
        GameTitle("CTR-P-AQ3E", "The Legend of Zelda: Ocarina of Time 3D", GameSystem.N3DS),
        GameTitle("CTR-P-BZLE", "The Legend of Zelda: A Link Between Worlds", GameSystem.N3DS),
        GameTitle("CTR-P-AJRE", "The Legend of Zelda: Majora's Mask 3D", GameSystem.N3DS),
        GameTitle("CTR-P-EKJA", "Pokémon X", GameSystem.N3DS),
        GameTitle("CTR-P-AXCE", "Super Smash Bros. for Nintendo 3DS", GameSystem.N3DS),
        GameTitle("CTR-P-EGDJ", "Animal Crossing: New Leaf", GameSystem.N3DS),
        GameTitle("CTR-P-AFEE", "Fire Emblem Awakening", GameSystem.N3DS)
    )

    fun titlesFor(system: GameSystem): List<GameTitle> = when (system) {
        GameSystem.WIIU -> WIIU
        GameSystem.WII -> WII
        GameSystem.DS -> DS
        GameSystem.N3DS -> N3DS
    }

    fun allTitles(): List<GameTitle> = GameSystem.entries.flatMap { titlesFor(it) }

    internal fun coverCatalogId(system: GameSystem, titleId: String): String {
        val code = titleId.trim().uppercase()
        val product = when (system) {
            GameSystem.WIIU -> code.removePrefix("WUP-P-").removePrefix("WUP-N-")
            GameSystem.WII -> code.removePrefix("RVL-")
            GameSystem.DS -> code.removePrefix("NTR-")
            GameSystem.N3DS -> code.removePrefix("CTR-P-").removePrefix("CTR-N-")
        }
        val hasPublisherCode = product.length == 6 && (system != GameSystem.WII || product.endsWith("01"))
        return if (hasPublisherCode) product.take(4) else product
    }

    internal fun matches(title: GameTitle, query: String): Boolean {
        val text = query.trim()
        if (text.isEmpty()) return true
        val normalized = text.filter(Char::isLetterOrDigit)
        val code = title.titleId.filter(Char::isLetterOrDigit)
        return title.name.contains(text, ignoreCase = true) ||
            (normalized.isNotEmpty() && code.contains(normalized, ignoreCase = true)) ||
            coverCatalogId(title.system, title.titleId) == coverCatalogId(title.system, text)
    }

    internal fun looksLikeCode(query: String): Boolean =
        query.trim().matches(Regex("[A-Za-z0-9]{4,6}|(?:WUP-[PN]-|RVL-|NTR-|CTR-[PN]-)[A-Za-z0-9]{4,6}", RegexOption.IGNORE_CASE))

    fun search(query: String, system: GameSystem?): List<GameTitle> {
        val q = query.trim().lowercase()
        if (q.isEmpty()) return if (system != null) titlesFor(system) else allTitles()
        val source = if (system != null) titlesFor(system) else allTitles()
        val qClean = q.replace("-", "").replace(" ", "").replace("_", "")

        return source.filter { t ->
            val tidClean = t.titleId.lowercase().replace("-", "").replace(" ", "").replace("_", "")
            val nameClean = t.name.lowercase()
            tidClean.contains(qClean) || nameClean.contains(q) || t.titleId.lowercase().contains(q)
        }
    }

    /** Recupera un título por su código exacto o coincidencia por nombre (case-insensitive). */
    fun byCode(code: String, system: GameSystem?): GameTitle? {
        val c = code.trim().lowercase()
        if (c.isEmpty()) return null
        val source = if (system != null) titlesFor(system) else allTitles()
        val cClean = c.replace("-", "").replace(" ", "").replace("_", "")

        return source.firstOrNull { t ->
            val tidClean = t.titleId.lowercase().replace("-", "").replace(" ", "").replace("_", "")
            tidClean == cClean || t.titleId.lowercase() == c
        } ?: source.firstOrNull { t ->
            t.name.lowercase() == c || t.name.lowercase().contains(c)
        }
    }
}
