package com.cremacloud.core

/**
 * Catálogo semilla (local) de títulos conocidos de Wii U, Wii, Nintendo DS y 3DS.
 *
 * Permite buscar carátulas por nombre o por código (Title ID de GameTDB) incluso
 * sin conexión. Es un punto de partida ampliable; los códigos usan el formato de
 * GameTDB (p. ej. "WUP-P-ALZP") que es el que acepta art.gametdb.com.
 */
object GameSeedCatalog {

    private val WIIU = listOf(
        GameTitle("WUP-P-ALZP", "Super Mario 3D World", GameSystem.WIIU),
        GameTitle("WUP-P-BMGE", "Mario Kart 8", GameSystem.WIIU),
        GameTitle("WUP-P-AXDE", "Splatoon", GameSystem.WIIU),
        GameTitle("WUP-P-WFUE", "Super Smash Bros. for Wii U", GameSystem.WIIU),
        GameTitle("WUP-P-ASME", "Super Mario Maker", GameSystem.WIIU),
        GameTitle("WUP-P-APAE", "The Legend of Zelda: Breath of the Wild", GameSystem.WIIU)
    )

    private val WII = listOf(
        GameTitle("RVL-RZDE", "The Legend of Zelda: Twilight Princess", GameSystem.WII),
        GameTitle("RVL-SMNE", "New Super Mario Bros. Wii", GameSystem.WII),
        GameTitle("RVL-RMCE", "Mario Kart Wii", GameSystem.WII),
        GameTitle("RVL-RSBE", "Super Smash Bros. Brawl", GameSystem.WII)
    )

    private val DS = listOf(
        GameTitle("A5DE", "Mario Kart DS", GameSystem.DS),
        GameTitle("AMCE", "New Super Mario Bros.", GameSystem.DS),
        GameTitle("ATXE", "Mario & Luigi: Bowser's Inside Story", GameSystem.DS)
    )

    private val N3DS = listOf(
        GameTitle("CTR-P-AMEE", "Mario Kart 7", GameSystem.N3DS),
        GameTitle("CTR-P-ASME", "Super Mario 3D Land", GameSystem.N3DS),
        GameTitle("CTR-P-APEE", "The Legend of Zelda: Ocarina of Time 3D", GameSystem.N3DS)
    )

    fun titlesFor(system: GameSystem): List<GameTitle> = when (system) {
        GameSystem.WIIU -> WIIU
        GameSystem.WII -> WII
        GameSystem.DS -> DS
        GameSystem.N3DS -> N3DS
    }

    fun allTitles(): List<GameTitle> = GameSystem.entries.flatMap { titlesFor(it) }

    fun search(query: String, system: GameSystem?): List<GameTitle> {
        val q = query.trim().lowercase()
        if (q.isEmpty()) return emptyList()
        val source = if (system != null) titlesFor(system) else allTitles()
        return source.filter {
            it.titleId.lowercase().contains(q) || it.name.lowercase().contains(q)
        }
    }

    /** Recupera un título por su código exacto (case-insensitive). */
    fun byCode(code: String, system: GameSystem?): GameTitle? {
        val c = code.trim().lowercase()
        val source = if (system != null) titlesFor(system) else allTitles()
        return source.firstOrNull { it.titleId.lowercase() == c }
    }
}
