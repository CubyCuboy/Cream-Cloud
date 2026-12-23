package com.cremacloud.ui

import com.cremacloud.core.tr

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.Crossfade
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.shrinkVertically
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.GridItemSpan
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.lazy.grid.rememberLazyGridState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import com.cremacloud.ui.FeedbackMaterialButton as Button
import com.cremacloud.ui.FeedbackMaterialOutlinedButton as OutlinedButton
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.PrimaryTabRow
import androidx.compose.material3.Surface
import androidx.compose.material3.Tab
import androidx.compose.material3.Text
import com.cremacloud.ui.FeedbackMaterialTextButton as TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.draw.scale
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.cremacloud.core.CoverOption
import com.cremacloud.core.CoverVariant
import com.cremacloud.core.RemoteCoverOption
import com.cremacloud.core.discoverRemoteCoverOptions
import com.cremacloud.core.loadRemoteCoverOption
import com.cremacloud.core.DownloadedCover
import com.cremacloud.core.GameSeedCatalog
import com.cremacloud.core.GameSystem
import com.cremacloud.core.visibleCoverSystems
import com.cremacloud.core.PlatformBackHandler
import com.cremacloud.core.GameTitle
import com.cremacloud.core.loadCoverPreview
import com.cremacloud.core.loadGameIcon
import com.cremacloud.core.loadRemoteCoverPreview
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.runInterruptible
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlin.time.Duration.Companion.seconds
import kotlin.time.TimeMark
import kotlin.time.TimeSource

private data class CoverEntry(
    val title: GameTitle,
    val saved: DownloadedCover?,
    val download: CoverDownload?
) {
    val status: String
        get() = when (download?.phase) {
            CoverDownloadPhase.QUEUED -> tr("ui_en_cola_89b245ca")
            CoverDownloadPhase.DOWNLOADING -> tr("ui_descargando_3043e804")
            CoverDownloadPhase.FAILED -> tr("ui_error_de_descarga_1679e016")
            null -> if (saved == null) tr("ui_sin_descargar_c0b0319f") else tr("ui_guardada_a83fd9b3")
        }
}

private const val CATALOG_BATCH_SIZE = 30

private enum class CoverTab { CATALOG, DOWNLOADED }

private enum class CatalogFilter(private val labelKey: String) {
    ALL("ui_todas_8a3c3440"), SAVED("ui_descargadas_c3ded3d4"), MISSING("ui_sin_descargar_c0b0319f");

    val label: String get() = tr(labelKey)


    fun matches(entry: CoverEntry): Boolean = when (this) {
        ALL -> true
        SAVED -> entry.saved != null
        MISSING -> entry.saved == null
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun CoversScreen(
    query: String,
    system: GameSystem,
    results: List<GameTitle>,
    catalogLoading: Boolean,
    catalogUnavailable: Boolean,
    onRetryCatalog: () -> Unit,
    onCheckCatalogConnection: suspend (GameSystem) -> Boolean,
    activityRequest: Int,
    requestedCover: GameTitle?,
    onConsumeActivityRequest: () -> Unit,
    onSelectionModeChange: (Boolean) -> Unit,
    allDownloaded: List<DownloadedCover>,
    downloads: Map<CoverKey, CoverDownload>,
    status: String?,
    onQueryChange: (String) -> Unit,
    onSystemChange: (GameSystem) -> Unit,
    onDownloadTitle: (GameTitle) -> Unit,
    onDownloadVariants: (GameTitle) -> Unit,
    onDownloadAlternative: suspend (GameTitle, RemoteCoverOption) -> String?,
    onDownloadMultiple: (List<GameTitle>) -> Unit,
    onDeleteCover: (DownloadedCover) -> Unit,
    onDeleteCovers: (List<DownloadedCover>) -> Unit,
    onDeleteAll: (GameSystem) -> Unit,
    onChangeActiveCover: (GameSystem, String, String?) -> Unit
) {
    val downloaded = remember(allDownloaded) { allDownloaded.filter { it.system in visibleCoverSystems } }
    var activeTab by rememberSaveable { mutableStateOf(CoverTab.CATALOG) }
    var selectedConsoleFilter by remember { mutableStateOf<GameSystem?>(null) }
    var downloadedQuery by remember { mutableStateOf("") }
    var catalogFilter by rememberSaveable { mutableStateOf(CatalogFilter.ALL) }
    var shownCount by rememberSaveable(system, query, catalogFilter) { mutableStateOf(CATALOG_BATCH_SIZE) }
    var batchOffline by remember(system, query, catalogFilter) { mutableStateOf(false) }
    var checkingBatch by remember(system, query, catalogFilter) { mutableStateOf(false) }
    val batchScope = rememberCoroutineScope()
    val checkBatch: (append: Boolean) -> Unit = { append ->
        if (!checkingBatch) {
            checkingBatch = true
            batchScope.launch {
                try {
                    val connected = onCheckCatalogConnection(system)
                    batchOffline = !connected
                    if (connected && append) shownCount += CATALOG_BATCH_SIZE
                } finally {
                    checkingBatch = false
                }
            }
        }
    }
    var confirmDeleteCover by remember { mutableStateOf<DownloadedCover?>(null) }

    val entries = remember(system, query, results, downloaded, downloads) {
        val saved = downloaded.filter { it.system == system }
        val activity = downloads.filterKeys { it.system == system }
        val savedById = saved.associateBy { GameSeedCatalog.coverCatalogId(system, it.titleId) }
        buildMap {
            for (title in results) {
                val file = savedById[GameSeedCatalog.coverCatalogId(system, title.titleId)]
                val resolved = if (file == null) title else title.copy(titleId = file.titleId)
                val key = coverKey(system, resolved.titleId)
                put(key, CoverEntry(resolved, file, activity[key]))
            }
            for (file in saved) {
                val key = coverKey(system, file.titleId)
                val title = GameTitle(file.titleId, file.name ?: file.titleId, system)
                if (key !in this && GameSeedCatalog.matches(title, query)) {
                    put(key, CoverEntry(title, file, activity[key]))
                }
            }
            for ((key, download) in activity) {
                if (key !in this && GameSeedCatalog.matches(download.title, query)) {
                    put(key, CoverEntry(download.title, savedById[GameSeedCatalog.coverCatalogId(system, key.titleId)], download))
                }
            }
        }
    }

    var selectedDetailTitle by remember { mutableStateOf<GameTitle?>(null) }
    var confirmDeleteAll by remember { mutableStateOf(false) }
    var confirmDeleteSelectedDownloaded by remember { mutableStateOf(false) }
    val previews = remember { CoverPreviewCache() }
    val uriHandler = LocalUriHandler.current

    // Multi-select state for catalog
    var isCatalogSelectMode by remember { mutableStateOf(false) }
    val selectedCatalogIds = remember { mutableStateListOf<CoverKey>() }

    // Multi-select state for downloaded covers
    var isDownloadedSelectMode by remember { mutableStateOf(false) }
    val selectedDownloadedKeys = remember { mutableStateListOf<CoverKey>() }

    val selectionActive = when (activeTab) {
        CoverTab.CATALOG -> isCatalogSelectMode
        CoverTab.DOWNLOADED -> isDownloadedSelectMode
    }
    LaunchedEffect(selectionActive) { onSelectionModeChange(selectionActive) }
    DisposableEffect(Unit) { onDispose { onSelectionModeChange(false) } }
    PlatformBackHandler(enabled = selectionActive) {
        selectedCatalogIds.clear()
        isCatalogSelectMode = false
        selectedDownloadedKeys.clear()
        isDownloadedSelectMode = false
    }

    // Grid state
    val catalogGridState = rememberLazyGridState()
    val downloadedGridState = rememberLazyGridState()

    LaunchedEffect(system, query, catalogFilter) { catalogGridState.scrollToItem(0) }
    LaunchedEffect(activityRequest) {
        if (activityRequest > 0) {
            activeTab = CoverTab.CATALOG
            catalogFilter = CatalogFilter.ALL
            shownCount = CATALOG_BATCH_SIZE
            isCatalogSelectMode = false
            selectedCatalogIds.clear()
            selectedDetailTitle = requestedCover?.takeIf { it.system in visibleCoverSystems }
            catalogGridState.scrollToItem(0)
            onConsumeActivityRequest()
        }
    }

    val filteredDownloadedCovers = remember(downloaded, selectedConsoleFilter, downloadedQuery) {
        downloaded.filter { cover ->
            val matchConsole = selectedConsoleFilter == null || cover.system == selectedConsoleFilter
            val matchQuery = downloadedQuery.isBlank() ||
                cover.name?.contains(downloadedQuery, ignoreCase = true) == true ||
                cover.titleId.contains(downloadedQuery, ignoreCase = true)
            matchConsole && matchQuery
        }
    }
    val snackbar = remember { SnackbarHostState() }
    LaunchedEffect(status) {
        if (status != null) snackbar.showSnackbar(status)
    }

    Box(Modifier.fillMaxSize()) {
        Column(modifier = Modifier.fillMaxSize()) {
            SelectionVisibility(!selectionActive) {
                Column(Modifier.fillMaxWidth().padding(bottom = 4.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    CollectionTabs(listOf(tr("ui_catalogo_d92b8115") to InteriorIcon.BUSCAR,
                        tr("ui_descargadas_bb008dab", downloaded.size) to InteriorIcon.RECIBIDOS), activeTab.ordinal) {
                        activeTab = CoverTab.entries[it]
                    }
                }
            }

            Crossfade(
                targetState = activeTab,
                animationSpec = tween(280),
                modifier = Modifier.weight(1f)
            ) { tab ->
                when (tab) {
                    CoverTab.CATALOG -> {
                        val filtered = remember(entries, catalogFilter) { entries.filterValues(catalogFilter::matches) }
                        val activity = filtered.filterValues { it.download != null }
                        val savedGroup = filtered.filterValues { it.download == null && it.saved != null }
                        val catalogGroup = filtered.filterValues { it.download == null && it.saved == null }
                        val groups = listOf(tr("ui_actividad_399313c0") to activity, tr("ui_sin_descargar_c0b0319f") to catalogGroup, tr("ui_guardadas_68545aed") to savedGroup)
                        val shownKeys = groups.asSequence()
                            .flatMap { (_, group) -> group.keys.asSequence() }
                            .take(shownCount).toSet()
                        val remaining = filtered.size - shownKeys.size
                        val eligible = filtered.filter { (id, entry) ->
                            id in shownKeys && entry.saved == null && entry.download?.isPending != true
                        }
                        val selected = selectedCatalogIds.mapNotNull { eligible[it]?.title }

                        Column(Modifier.fillMaxSize().padding(horizontal = 2.dp)) {
                            SelectionVisibility(!isCatalogSelectMode) {
                                Column(
                                    modifier = Modifier.fillMaxWidth().padding(top = 8.dp, bottom = 6.dp),
                                    verticalArrangement = Arrangement.spacedBy(8.dp)
                                ) {
                                    Row(
                                        Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                                    ) {
                                        visibleCoverSystems.forEach { console ->
                                            FilterChip(
                                                selected = console == system,
                                                onClick = {
                                                    onSystemChange(console)
                                                    selectedCatalogIds.clear()
                                                    isCatalogSelectMode = false
                                                },
                                                label = { Text(console.labelEs) }
                                            )
                                        }
                                    }

                                    Row(verticalAlignment = Alignment.CenterVertically) {
                                        OutlinedTextField(
                                            value = query,
                                            onValueChange = {
                                                onQueryChange(it)
                                                selectedCatalogIds.clear()
                                            },
                                            label = { Text(tr("ui_buscar_por_nombre_o_22d827d0")) },
                                            leadingIcon = { InteriorGlyph(InteriorIcon.BUSCAR, Modifier.size(18.dp), MaterialTheme.colorScheme.primary) },
                                            singleLine = true,
                                            modifier = Modifier.weight(1f)
                                        )
                                        CatalogFilterMenu(catalogFilter) { filter ->
                                            if (catalogFilter != filter) {
                                                catalogFilter = filter
                                                selectedCatalogIds.clear()
                                                isCatalogSelectMode = false
                                            }
                                        }
                                    }

                                }
                            }
                            SelectionVisibility(isCatalogSelectMode) {
                                FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                                    TextButton(onClick = {
                                        selectedCatalogIds.clear()
                                        isCatalogSelectMode = false
                                    }) { Text(tr("ui_cancelar_c111e0ab")) }
                                    Button(enabled = selected.isNotEmpty(), onClick = {
                                        onDownloadMultiple(selected)
                                        selectedCatalogIds.clear()
                                        isCatalogSelectMode = false
                                    }) { Text(tr("ui_descargar_a94a8a46", selected.size)) }
                                    TextButton(enabled = eligible.isNotEmpty(), onClick = {
                                        onDownloadMultiple(eligible.values.map { it.title })
                                        selectedCatalogIds.clear()
                                        isCatalogSelectMode = false
                                    }) { Text(tr("ui_descargar_cargadas_912dec47", eligible.size)) }
                                }
                            }
                            LazyVerticalGrid(
                                columns = GridCells.Adaptive(minSize = 146.dp),
                                state = catalogGridState,
                                modifier = Modifier.weight(1f).fillMaxWidth(),
                                horizontalArrangement = Arrangement.spacedBy(10.dp),
                                verticalArrangement = Arrangement.spacedBy(10.dp)
                            ) {
                                for ((label, group) in groups) {
                                    val page = group.keys.filter { it in shownKeys }
                                    if (page.isEmpty()) continue
                                    if (!isCatalogSelectMode) {
                                        item(key = label, span = { GridItemSpan(maxLineSpan) }) {
                                            Text(
                                                "$label (${group.size})",
                                                style = MaterialTheme.typography.titleMedium,
                                                fontWeight = FontWeight.Bold,
                                                modifier = Modifier.padding(top = 8.dp)
                                            )
                                        }
                                    }
                                    items(page, key = { it.titleId }) { id ->
                                        val entry = group.getValue(id)
                                        val isSelected = id in eligible && id in selectedCatalogIds
                                        CatalogCoverCard(
                                            entry = entry,
                                            previews = previews,
                                            isSelectMode = isCatalogSelectMode && id in eligible,
                                            isSelected = isSelected,
                                            onSelectToggle = {
                                                if (isSelected) selectedCatalogIds.remove(id) else selectedCatalogIds.add(id)
                                            },
                                            onLongClick = if (id !in eligible) null else {
                                                {
                                                    isCatalogSelectMode = true
                                                    if (!isSelected) selectedCatalogIds.add(id)
                                                }
                                            },
                                            onClick = {
                                                if (isCatalogSelectMode) {
                                                    if (id in eligible) {
                                                        if (isSelected) selectedCatalogIds.remove(id) else selectedCatalogIds.add(id)
                                                    }
                                                } else {
                                                    selectedDetailTitle = entry.title
                                                }
                                            }
                                        )
                                    }
                                }

                                if (!isCatalogSelectMode) {
                                    item(key = "catalog-footer", span = { GridItemSpan(maxLineSpan) }) {
                                        val showRemoteState = catalogFilter != CatalogFilter.SAVED
                                        CatalogFooter(
                                            remaining = remaining,
                                            loading = showRemoteState && catalogLoading,
                                            checkingBatch = checkingBatch,
                                            unavailable = showRemoteState && (catalogUnavailable || batchOffline),
                                            emptyMessage = if (filtered.isEmpty() && (!showRemoteState || !catalogLoading)) {
                                                when (catalogFilter) {
                                                    CatalogFilter.SAVED -> tr("ui_no_hay_caratulas_descargadas_796407d8")
                                                    CatalogFilter.MISSING -> tr("ui_no_hay_caratulas_pendientes_6cdac3e6")
                                                    CatalogFilter.ALL -> tr("ui_no_hay_caratulas_que_eb0e7085")
                                                }
                                            } else null,
                                            onLoadMore = {
                                                if (!showRemoteState || catalogUnavailable || catalogLoading || batchOffline) {
                                                    shownCount += CATALOG_BATCH_SIZE
                                                } else {
                                                    checkBatch(true)
                                                }
                                            },
                                            onRetry = {
                                                if (batchOffline) checkBatch(remaining > 0) else onRetryCatalog()
                                            },
                                            onOpenSource = { uriHandler.openUri("https://www.gametdb.com/") }
                                        )
                                    }
                                }
                            }
                        }
                    }

                    CoverTab.DOWNLOADED -> {
                        Column(modifier = Modifier.fillMaxSize().padding(horizontal = 2.dp)) {
                            SelectionVisibility(!isDownloadedSelectMode) {
                                Column(
                                    modifier = Modifier.padding(top = 10.dp, bottom = 4.dp),
                                    verticalArrangement = Arrangement.spacedBy(8.dp)
                                ) {
                                    Row(verticalAlignment = Alignment.CenterVertically) {
                                        OutlinedTextField(
                                            value = downloadedQuery,
                                            onValueChange = {
                                                downloadedQuery = it
                                                selectedDownloadedKeys.clear()
                                            },
                                            label = { Text(tr("ui_buscar_descargadas_9c7ca4e2")) },
                                            leadingIcon = { InteriorGlyph(InteriorIcon.BUSCAR, Modifier.size(18.dp), MaterialTheme.colorScheme.primary) },
                                            singleLine = true,
                                            modifier = Modifier.weight(1f)
                                        )
                                        if (!isDownloadedSelectMode && filteredDownloadedCovers.isNotEmpty()) {
                                            CoverActions(tr("ui_gestionar_caratulas_descargadas_ff05b829")) { close ->
                                                DropdownMenuItem(
                                                    text = { Text(tr("ui_seleccionar_caratulas_103976bc")) },
                                                    onClick = {
                                                                close()
                                                                isDownloadedSelectMode = true
                                                            }
                                                )
                                                val console = selectedConsoleFilter
                                                if (console != null && downloadedQuery.isBlank() &&
                                                    downloads.none { (key, value) -> key.system == console && value.isPending }
                                                ) {
                                                    DropdownMenuItem(
                                                        text = { Text(tr("ui_borrar_todas_de_a1d723e1", console.labelEs), color = MaterialTheme.colorScheme.error) },
                                                        onClick = {
                                                                close()
                                                                confirmDeleteAll = true
                                                            }
                                                    )
                                                }
                                            }
                                        }
                                    }

                                    Row(
                                        Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                                    ) {
                                        (listOf(null) + visibleCoverSystems).forEach { console ->
                                            FilterChip(
                                                selected = console == selectedConsoleFilter,
                                                onClick = {
                                                    selectedConsoleFilter = console
                                                    selectedDownloadedKeys.clear()
                                                },
                                                label = { Text(console?.labelEs ?: tr("ui_todas_8a3c3440")) }
                                            )
                                        }
                                    }

                                }
                            }
                            SelectionVisibility(isDownloadedSelectMode) {
                                DownloadedSelectionActions(
                                    selected = selectedDownloadedKeys.size,
                                    total = filteredDownloadedCovers.size,
                                    onCancel = {
                                        selectedDownloadedKeys.clear()
                                        isDownloadedSelectMode = false
                                    },
                                    onSelectAll = {
                                        val allSelected = selectedDownloadedKeys.size == filteredDownloadedCovers.size
                                        selectedDownloadedKeys.clear()
                                        if (!allSelected) {
                                            selectedDownloadedKeys.addAll(filteredDownloadedCovers.map { coverKey(it.system, it.titleId) })
                                        }
                                    },
                                    onAction = { confirmDeleteSelectedDownloaded = true }
                                )
                            }

                            LazyVerticalGrid(
                                columns = GridCells.Adaptive(minSize = 146.dp),
                                state = downloadedGridState,
                                modifier = Modifier.fillMaxSize(),
                                horizontalArrangement = Arrangement.spacedBy(10.dp),
                                verticalArrangement = Arrangement.spacedBy(10.dp)
                            ) {
                                items(filteredDownloadedCovers, key = { "${it.system.key}_${it.titleId}" }) { cover ->
                                    val key = coverKey(cover.system, cover.titleId)
                                    val isSelected = key in selectedDownloadedKeys
                                    val entry = CoverEntry(
                                        title = GameTitle(cover.titleId, cover.name ?: cover.titleId, cover.system),
                                        saved = cover,
                                        download = downloads[key]
                                    )

                                    DownloadedCoverCard(
                                        entry = entry,
                                        previews = previews,
                                        isSelectMode = isDownloadedSelectMode,
                                        isSelected = isSelected,
                                        onSelectToggle = {
                                            if (isSelected) selectedDownloadedKeys.remove(key) else selectedDownloadedKeys.add(key)
                                        },
                                        onClick = {
                                            if (isDownloadedSelectMode) {
                                                if (isSelected) selectedDownloadedKeys.remove(key) else selectedDownloadedKeys.add(key)
                                            } else {
                                                selectedDetailTitle = entry.title
                                            }
                                        }
                                    )
                                }

                                if (filteredDownloadedCovers.isEmpty()) {
                                    item(span = { GridItemSpan(maxLineSpan) }) {
                                        EmptyState(
                                            if (downloaded.isEmpty()) tr("ui_sin_caratulas_descargadas_898073de") else tr("ui_sin_coincidencias_ff98e513"),
                                            if (downloaded.isEmpty()) tr("ui_descarga_una_caratula_desde_99893e8b") else
                                                tr("ui_prueba_con_otro_filtro_ee1c82b3")
                                        )
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        SnackbarHost(snackbar, Modifier.align(Alignment.BottomCenter))
    }

    selectedDetailTitle?.let { title ->
        val id = coverKey(title.system, title.titleId)
        val saved = downloaded.firstOrNull { coverKey(it.system, it.titleId) == id }
        val entry = CoverEntry(title, saved, downloads[id])
        CoverDetails(
            entry = entry,
            previews = previews,
            onClose = { selectedDetailTitle = null },
            onDownload = { onDownloadTitle(title) },
            onDownloadVariants = { onDownloadVariants(title) },
            onDownloadAlternative = { onDownloadAlternative(title, it) },
            onDelete = { confirmDeleteCover = saved },
            onChangeActiveVariant = { variant ->
                onChangeActiveCover(title.system, saved?.titleId ?: title.titleId, variant?.path)
            }
        )
    }

    confirmDeleteCover?.let { cover ->
        AlertDialog(
            onDismissRequest = { confirmDeleteCover = null },
            title = { Text(tr("ui_eliminar_esta_caratula_a5b3f204")) },
            text = { Text(tr("ui_se_eliminaran_la_caratula_1085f136")) },
            confirmButton = {
                TextButton(onClick = {
                    confirmDeleteCover = null
                    selectedDetailTitle = null
                    onDeleteCover(cover)
                }) { Text(tr("ui_eliminar_54e140f9"), color = MaterialTheme.colorScheme.error) }
            },
            dismissButton = { TextButton(onClick = { confirmDeleteCover = null }) { Text(tr("ui_cancelar_c111e0ab")) } }
        )
    }

    // Bulk Delete Dialogs
    val consoleToDelete = selectedConsoleFilter
    if (confirmDeleteAll && consoleToDelete != null) {
        AlertDialog(
            onDismissRequest = { confirmDeleteAll = false },
            title = { Text(tr("ui_borrar_todas_las_caratulas_5b1b7843")) },
            text = { Text(tr("ui_se_eliminaran_todas_las_61e6a88d", consoleToDelete.labelEs)) },
            confirmButton = {
                TextButton(onClick = {
                    confirmDeleteAll = false
                    onDeleteAll(consoleToDelete)
                }) { Text(tr("ui_borrar_todas_b303e6fd"), color = MaterialTheme.colorScheme.error) }
            },
            dismissButton = { TextButton(onClick = { confirmDeleteAll = false }) { Text(tr("ui_cancelar_c111e0ab")) } }
        )
    }

    if (confirmDeleteSelectedDownloaded) {
        AlertDialog(
            onDismissRequest = { confirmDeleteSelectedDownloaded = false },
            title = { Text(tr("ui_eliminar_caratulas_b2d188be", selectedDownloadedKeys.size)) },
            text = { Text(tr("ui_se_eliminaran_las_caratulas_295dbddc")) },
            confirmButton = {
                TextButton(onClick = {
                    confirmDeleteSelectedDownloaded = false
                    val toDelete = downloaded.filter { coverKey(it.system, it.titleId) in selectedDownloadedKeys }
                    onDeleteCovers(toDelete)
                    selectedDownloadedKeys.clear()
                    isDownloadedSelectMode = false
                }) { Text(tr("ui_eliminar_54e140f9"), color = MaterialTheme.colorScheme.error) }
            },
            dismissButton = { TextButton(onClick = { confirmDeleteSelectedDownloaded = false }) { Text(tr("ui_cancelar_c111e0ab")) } }
        )
    }
}

@Composable
private fun SelectionVisibility(visible: Boolean, content: @Composable () -> Unit) {
    AnimatedVisibility(
        visible = visible,
        enter = expandVertically(expandFrom = Alignment.Top) + fadeIn(),
        exit = shrinkVertically(shrinkTowards = Alignment.Top) + fadeOut()
    ) { content() }
}

@Composable
private fun CatalogFilterMenu(selected: CatalogFilter, onSelect: (CatalogFilter) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Box {
        IconButton(onClick = { expanded = true }) {
            CoverActionIcon(
                CoverGlyph.FILTER,
                tr("ui_filtrar_caratulas_filtro_actual_fae8254d", selected.label),
                tint = if (selected == CatalogFilter.ALL) MaterialTheme.colorScheme.onSurface
                    else MaterialTheme.colorScheme.primary
            )
        }
        DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
            CatalogFilter.entries.forEach { filter ->
                DropdownMenuItem(
                    text = { Text(filter.label) },
                    trailingIcon = {
                        if (filter == selected) Text("✓", color = MaterialTheme.colorScheme.primary)
                    },
                    modifier = Modifier.semantics { this.selected = filter == selected },
                    onClick = {
                        expanded = false
                        onSelect(filter)
                    }
                )
            }
        }
    }
}

@Composable
private fun CatalogFooter(
    remaining: Int,
    loading: Boolean,
    checkingBatch: Boolean,
    unavailable: Boolean,
    emptyMessage: String?,
    onLoadMore: () -> Unit,
    onRetry: () -> Unit,
    onOpenSource: () -> Unit
) {
    val colors = MaterialTheme.colorScheme
    val canLoadMore = remaining > 0
    val title = when {
        checkingBatch -> tr("ui_cargando_mas_caratulas_03631bf6")
        unavailable -> tr("ui_sin_conexion_con_gametdb_0993c576")
        canLoadMore -> tr("ui_hay_mas_caratulas_8274ef49")
        loading -> tr("ui_cargando_mas_caratulas_03631bf6")
        emptyMessage != null -> emptyMessage
        else -> tr("ui_no_hay_mas_caratulas_08fab698")
    }
    Surface(
        modifier = Modifier.fillMaxWidth().padding(top = 4.dp, bottom = 12.dp),
        shape = MaterialTheme.shapes.medium,
        color = if (unavailable) colors.errorContainer else colors.surfaceContainerLow,
        contentColor = if (unavailable) colors.onErrorContainer else colors.onSurface
    ) {
        Column(
            Modifier.fillMaxWidth().padding(16.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            if (checkingBatch || canLoadMore || (loading && !unavailable)) {
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    repeat(3) {
                        Box(Modifier.size(width = 30.dp, height = 40.dp).clip(MaterialTheme.shapes.small)) {
                            if (checkingBatch || (loading && !canLoadMore)) CoverSkeleton()
                            else Box(Modifier.fillMaxSize().background(colors.surfaceVariant))
                        }
                    }
                }
            }
            Text(
                title,
                modifier = Modifier.semantics { liveRegion = LiveRegionMode.Polite },
                style = MaterialTheme.typography.titleSmall,
                textAlign = TextAlign.Center
            )
            when {
                checkingBatch -> Unit
                unavailable -> Text(
                    if (canLoadMore) tr("ui_puedes_cargar_otro_lote_cfa887fe")
                    else tr("ui_no_quedan_titulos_en_ba37a825"),
                    style = MaterialTheme.typography.bodySmall,
                    textAlign = TextAlign.Center
                )
                canLoadMore -> Text(
                    tr("ui_siguiente_lote_f8ba3e3f", minOf(remaining, CATALOG_BATCH_SIZE)),
                    style = MaterialTheme.typography.bodySmall
                )
            }
            if (!checkingBatch) {
                if (canLoadMore) Button(onClick = onLoadMore) { Text(tr("ui_cargar_mas_0f4ab4bc")) }
                if (unavailable) TextButton(onClick = onRetry) { Text(tr("ui_reintentar_adec7b4f")) }
            }
            TextButton(onClick = onOpenSource) { Text(tr("ui_catalogo_de_gametdb_1fe8fb77")) }
        }
    }
}

@Composable
private fun CoverActions(label: String, content: @Composable (close: () -> Unit) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    Box {
        IconButton(onClick = { expanded = true }) { CoverActionIcon(CoverGlyph.MORE, label) }
        DropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
            content { expanded = false }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun DownloadedSelectionActions(
    selected: Int,
    total: Int,
    onCancel: () -> Unit,
    onSelectAll: () -> Unit,
    onAction: () -> Unit
) {
    FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
        TextButton(onClick = onCancel) { Text(tr("ui_cancelar_c111e0ab")) }
        if (total > 0) {
            TextButton(onClick = onSelectAll) {
                Text(if (selected == total) tr("ui_quitar_seleccion_ee757109") else tr("ui_todas_8a3c3440"))
            }
        }
        if (selected > 0) {
            Button(
                onClick = onAction,
                colors = ButtonDefaults.buttonColors(
                    containerColor = MaterialTheme.colorScheme.error,
                    contentColor = MaterialTheme.colorScheme.onError
                )
            ) { Text(tr("ui_eliminar_1d86cab4", selected)) }
        }
    }
}

// Catalog item card with glowing download border and icon badge
@Composable
private fun CatalogCoverCard(
    entry: CoverEntry,
    previews: CoverPreviewCache,
    isSelectMode: Boolean,
    isSelected: Boolean,
    onSelectToggle: () -> Unit,
    onClick: () -> Unit,
    onLongClick: (() -> Unit)?
) {
    val downloading = entry.download?.phase == CoverDownloadPhase.DOWNLOADING
    val failed = entry.download?.phase == CoverDownloadPhase.FAILED
    val saved = entry.saved != null

    val animatedBorderColor by animateFloatAsState(
        targetValue = if (downloading) 1f else 0f,
        animationSpec = tween(400),
        label = "borderAnim"
    )

    val borderModifier = if (downloading) {
        Modifier.border(
            width = 2.dp,
            brush = Brush.sweepGradient(
                listOf(
                    MaterialTheme.colorScheme.primary,
                    MaterialTheme.colorScheme.tertiary,
                    MaterialTheme.colorScheme.primary
                )
            ),
            shape = RoundedCornerShape(12.dp)
        )
    } else if (isSelected) {
        Modifier.border(
            width = 2.dp,
            color = MaterialTheme.colorScheme.primary,
            shape = RoundedCornerShape(12.dp)
        )
    } else Modifier

    val shape = RoundedCornerShape(15.dp)
    Card(
        border = androidx.compose.foundation.BorderStroke(1.dp, MaterialTheme.colorScheme.outlineVariant),
        modifier = Modifier.fillMaxWidth().then(borderModifier).clip(shape)
            .semantics { if (isSelectMode) selected = isSelected }
            .combinedClickable(
                role = Role.Button,
                onClick = onClick,
                onLongClick = onLongClick,
                onLongClickLabel = tr("ui_seleccionar_caratula_a68cce58")
            ),
        shape = shape,
        colors = CardDefaults.cardColors(
            containerColor = if (isSelected) MaterialTheme.colorScheme.primaryContainer.copy(alpha = 0.4f)
            else MaterialTheme.colorScheme.surface
        )
    ) {
        Box(modifier = Modifier.fillMaxWidth()) {
            Column(
                modifier = Modifier.padding(8.dp),
                verticalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                Box(modifier = Modifier.fillMaxWidth().aspectRatio(0.85f).clip(RoundedCornerShape(9.dp))
                    .background(MaterialTheme.colorScheme.surfaceVariant)) {
                    CoverArt(entry, previews, Modifier.fillMaxSize())

                    // Game Icon Overlay Badge (top left)
                    entry.saved?.iconPath?.let { iconPath ->
                        Box(
                            modifier = Modifier
                                .align(Alignment.TopStart)
                                .padding(4.dp)
                                .size(28.dp)
                                .clip(CircleShape)
                                .background(MaterialTheme.colorScheme.surface.copy(alpha = 0.9f))
                                .border(1.dp, MaterialTheme.colorScheme.outlineVariant, CircleShape),
                            contentAlignment = Alignment.Center
                        ) {
                            GameIconImage(iconPath = iconPath, modifier = Modifier.size(24.dp).clip(CircleShape))
                        }
                    }

                    // Success completion checkmark animation (top right)
                    if (saved) {
                        val scale by animateFloatAsState(targetValue = 1f, animationSpec = tween(300), label = "checkmarkScale")
                        Box(
                            modifier = Modifier
                                .align(Alignment.TopEnd)
                                .padding(4.dp)
                                .size(22.dp)
                                .scale(scale)
                                .clip(CircleShape)
                                .background(Color(0xFF2E7D32)),
                            contentAlignment = Alignment.Center
                        ) {
                            Text("✓", color = Color.White, fontWeight = FontWeight.Bold, style = MaterialTheme.typography.labelSmall)
                        }
                    }
                }

                CollectionLabel(entry.title.system.labelEs)
                Text(
                    text = entry.title.name,
                    style = MaterialTheme.typography.titleSmall,
                    maxLines = 2,
                    minLines = 2,
                    overflow = TextOverflow.Ellipsis
                )
                Text(
                    text = entry.title.titleId,
                    style = MaterialTheme.typography.bodySmall,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )

                CoverStatus(entry)
            }

            // Selection Checkbox Overlay
            if (isSelectMode) {
                Checkbox(
                    checked = isSelected,
                    onCheckedChange = { onSelectToggle() },
                    modifier = Modifier.align(Alignment.TopStart).padding(4.dp)
                )
            }
        }
    }
}

// Downloaded cover item card
@Composable
private fun DownloadedCoverCard(
    entry: CoverEntry,
    previews: CoverPreviewCache,
    isSelectMode: Boolean,
    isSelected: Boolean,
    onSelectToggle: () -> Unit,
    onClick: () -> Unit
) {
    Card(
        onClick = onClick,
        modifier = Modifier.fillMaxWidth().then(
            if (isSelected) Modifier.border(2.dp, MaterialTheme.colorScheme.primary, RoundedCornerShape(12.dp))
            else Modifier
        ),
        shape = RoundedCornerShape(15.dp),
        border = androidx.compose.foundation.BorderStroke(1.dp, MaterialTheme.colorScheme.outlineVariant),
        colors = CardDefaults.cardColors(containerColor = if (isSelected) MaterialTheme.colorScheme.primaryContainer
            else MaterialTheme.colorScheme.surface)
    ) {
        Box(modifier = Modifier.fillMaxWidth()) {
            Column(
                modifier = Modifier.padding(8.dp),
                verticalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                Box(modifier = Modifier.fillMaxWidth().aspectRatio(0.85f).clip(RoundedCornerShape(9.dp))
                    .background(MaterialTheme.colorScheme.surfaceVariant)) {
                    CoverArt(entry, previews, Modifier.fillMaxSize())

                    // Game Icon Overlay Badge (top left)
                    entry.saved?.iconPath?.let { iconPath ->
                        Box(
                            modifier = Modifier
                                .align(Alignment.TopStart)
                                .padding(4.dp)
                                .size(30.dp)
                                .clip(CircleShape)
                                .background(MaterialTheme.colorScheme.surface.copy(alpha = 0.95f))
                                .border(1.dp, MaterialTheme.colorScheme.primary.copy(alpha = 0.4f), CircleShape),
                            contentAlignment = Alignment.Center
                        ) {
                            GameIconImage(iconPath = iconPath, modifier = Modifier.size(26.dp).clip(CircleShape))
                        }
                    }
                }

                CollectionLabel(entry.title.system.labelEs)
                Text(
                    text = entry.title.name,
                    style = MaterialTheme.typography.titleSmall,
                    maxLines = 2,
                    minLines = 2,
                    overflow = TextOverflow.Ellipsis
                )

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(
                        text = entry.saved?.let { formatByteSize(it.bytes) } ?: "",
                        style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )
                    entry.saved?.variants?.takeIf { it.isNotEmpty() }?.let { variants ->
                        Surface(
                            shape = RoundedCornerShape(4.dp),
                            color = MaterialTheme.colorScheme.secondaryContainer
                        ) {
                            Text(
                                text = "${variants.size} var.",
                                style = MaterialTheme.typography.labelSmall,
                                modifier = Modifier.padding(horizontal = 4.dp, vertical = 2.dp)
                            )
                        }
                    }
                }
            }

            if (isSelectMode) {
                Checkbox(
                    checked = isSelected,
                    onCheckedChange = { onSelectToggle() },
                    modifier = Modifier.align(Alignment.TopStart).padding(4.dp)
                )
            }
        }
    }
}

@Composable
private fun GameIconImage(iconPath: String, modifier: Modifier = Modifier) {
    val bitmap by produceState<ImageBitmap?>(initialValue = null, key1 = iconPath) {
        value = withContext(Dispatchers.IO) { loadCoverPreview(iconPath) }
    }
    if (bitmap != null) {
        Image(
            bitmap = bitmap!!,
            contentDescription = tr("ui_icono_del_juego_805c2d23"),
            contentScale = ContentScale.Crop,
            modifier = modifier
        )
    }
}

private sealed interface CoverArtwork {
    data object Loading : CoverArtwork
    data object Unavailable : CoverArtwork
    data class Ready(val bitmap: ImageBitmap) : CoverArtwork
}

private class CoverPreviewCache {
    private data class Cached(val artwork: CoverArtwork, val loadedAt: TimeMark)

    private val workers = Array(3) { Mutex() }
    private val cache = LinkedHashMap<CoverKey, Cached>()

    fun peek(id: CoverKey): CoverArtwork? {
        val cached = cache[id] ?: return null
        if (cached.artwork == CoverArtwork.Unavailable && cached.loadedAt.elapsedNow() >= 30.seconds) {
            return null
        }
        return cached.artwork
    }

    suspend fun load(id: CoverKey, title: GameTitle): CoverArtwork {
        peek(id)?.let { return it }
        val worker = workers[(id.hashCode() and Int.MAX_VALUE) % workers.size]
        return worker.withLock {
            peek(id)?.let { return@withLock it }
            val bitmap = runInterruptible(Dispatchers.IO) { loadRemoteCoverPreview(title) }
            val artwork = bitmap?.let { CoverArtwork.Ready(it) } ?: CoverArtwork.Unavailable
            cache[id] = Cached(artwork, TimeSource.Monotonic.markNow())
            if (cache.size > 48) cache.remove(cache.keys.first())
            artwork
        }
    }
}

@Composable
private fun CoverArt(
    entry: CoverEntry,
    previews: CoverPreviewCache,
    modifier: Modifier,
    variant: CoverVariant? = null
) {
    val cover = entry.saved
    val imagePath = variant?.path ?: cover?.path
    val imageBytes = variant?.bytes ?: cover?.bytes
    val id = coverKey(entry.title.system, entry.title.titleId)
    val artwork by produceState(
        initialValue = if (imagePath == null) previews.peek(id) ?: CoverArtwork.Loading else CoverArtwork.Loading,
        key1 = id,
        key2 = imagePath,
        key3 = imageBytes
    ) {
        val local = if (imagePath != null) withContext(Dispatchers.IO) { loadCoverPreview(imagePath) } else null
        value = when {
            local != null -> CoverArtwork.Ready(local)
            variant != null -> CoverArtwork.Unavailable
            else -> previews.load(id, entry.title)
        }
    }
    val shape = MaterialTheme.shapes.medium
    Crossfade(
        targetState = artwork,
        modifier = modifier.clip(shape).background(MaterialTheme.colorScheme.surfaceVariant),
        animationSpec = tween(220),
        label = "coverArtwork"
    ) { state ->
        Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            when (state) {
                CoverArtwork.Loading -> CoverSkeleton()
                CoverArtwork.Unavailable -> Text(
                    tr("ui_vista_previa_no_disponible_4aab5606"),
                    modifier = Modifier.padding(8.dp),
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center
                )
                is CoverArtwork.Ready -> Image(
                    bitmap = state.bitmap,
                    contentDescription = tr("ui_caratula_de_c06be858", entry.title.name),
                    contentScale = ContentScale.Fit,
                    modifier = Modifier.fillMaxSize()
                )
            }
        }
    }
}

@Composable
private fun CoverSkeleton() {
    val transition = rememberInfiniteTransition(label = "coverSkeleton")
    val sweep by transition.animateFloat(
        initialValue = -0.65f,
        targetValue = 1.65f,
        animationSpec = infiniteRepeatable(tween(1250, easing = LinearEasing)),
        label = "skeletonSweep"
    )
    val base = MaterialTheme.colorScheme.surfaceVariant
    val highlight = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.14f)
    Box(
        Modifier.fillMaxSize()
            .semantics { contentDescription = tr("ui_cargando_vista_previa_e5ac4e85") }
            .drawBehind {
                val center = size.width * sweep
                drawRect(base)
                drawRect(
                    brush = Brush.linearGradient(
                        colors = listOf(Color.Transparent, highlight, Color.Transparent),
                        start = Offset(center - size.width * 0.32f, 0f),
                        end = Offset(center + size.width * 0.32f, size.height * 0.35f)
                    )
                )
            }
    )
}

@Composable
private fun CoverStatus(entry: CoverEntry) {
    Crossfade(targetState = entry.status, animationSpec = tween(220), label = "coverStatus") { label ->
        val downloading = label == tr("ui_descargando_3043e804")
        Column(
            modifier = Modifier.fillMaxWidth().heightIn(min = 24.dp),
            verticalArrangement = Arrangement.spacedBy(4.dp)
        ) {
            Text(
                label,
                style = MaterialTheme.typography.labelSmall,
                color = when (label) {
                    tr("ui_error_de_descarga_1679e016") -> MaterialTheme.colorScheme.error
                    tr("ui_sin_descargar_c0b0319f") -> MaterialTheme.colorScheme.onSurfaceVariant
                    tr("ui_guardada_a83fd9b3") -> Color(0xFF2E7D32)
                    else -> MaterialTheme.colorScheme.primary
                }
            )
            if (downloading) {
                val batch = entry.download?.progress
                if (batch != null && batch.total > 0) {
                    val progress by animateFloatAsState(batch.checked.toFloat() / batch.total, label = "coverBatch")
                    LinearProgressIndicator(progress = { progress }, modifier = Modifier.fillMaxWidth())
                    Text(
                        "${batch.checked}/${batch.total} comprobadas · ${batch.saved} nuevas",
                        style = MaterialTheme.typography.labelSmall
                    )
                } else {
                    LinearProgressIndicator(modifier = Modifier.fillMaxWidth())
                }
            }
        }
    }
}

@Composable
private fun CoverDetails(
    entry: CoverEntry,
    previews: CoverPreviewCache,
    onClose: () -> Unit,
    onDownload: () -> Unit,
    onDownloadVariants: () -> Unit,
    onDownloadAlternative: suspend (RemoteCoverOption) -> String?,
    onDelete: () -> Unit,
    onChangeActiveVariant: (CoverVariant?) -> Unit
) {
    val pending = entry.download?.isPending == true
    val cover = entry.saved
    val title = entry.title
    val scope = rememberCoroutineScope()
    var gameIcon by remember(title) { mutableStateOf<ImageBitmap?>(null) }
    var downloadingIcon by remember(title) { mutableStateOf(false) }
    var iconMessage by remember(title) { mutableStateOf<String?>(null) }
    LaunchedEffect(title) {
        gameIcon = withContext(Dispatchers.IO) { loadGameIcon(title, allowDownload = false) }
    }

    AlertDialog(
        onDismissRequest = onClose,
        title = { Text(title.name) },
        text = {
            Column(
                modifier = Modifier.verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                if (cover != null) {
                    CoverCarousel(
                        entry, cover, previews, pending, onDownloadAlternative, onChangeActiveVariant
                    )
                } else {
                    CoverArt(entry, previews, Modifier.fillMaxWidth().height(200.dp))
                }

                Text("${title.system.labelEs} · ${title.titleId}", style = MaterialTheme.typography.bodySmall)
                Row(
                    horizontalArrangement = Arrangement.spacedBy(12.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    gameIcon?.let { Image(it, contentDescription = tr("ui_icono_del_juego_805c2d23"), modifier = Modifier.size(48.dp)) }
                    OutlinedButton(enabled = !downloadingIcon && gameIcon == null, onClick = {
                        downloadingIcon = true
                        iconMessage = null
                        scope.launch {
                            try {
                                gameIcon = withContext(Dispatchers.IO) { loadGameIcon(title, allowDownload = true) }
                                iconMessage = if (gameIcon == null) tr("ui_no_se_encontro_un_e103c4e9") else null
                            } finally {
                                downloadingIcon = false
                            }
                        }
                    }) {
                        Text(when {
                            downloadingIcon -> tr("ui_descargando_icono_e86b74a4")
                            gameIcon != null -> tr("ui_icono_descargado_19e166e8")
                            else -> tr("ui_descargar_icono_9d135b18")
                        })
                    }
                }
                iconMessage?.let { Text(it, color = MaterialTheme.colorScheme.error) }
                if (pending) CoverStatus(entry)
                entry.download?.error?.let { Text(it, color = MaterialTheme.colorScheme.error) }

                if (cover != null && !pending) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.SpaceBetween
                    ) {
                        Text(formatByteSize(cover.bytes), style = MaterialTheme.typography.bodySmall)
                        CoverActions(tr("ui_opciones_de_la_caratula_5755840c")) { close ->
                            DropdownMenuItem(
                                text = { Text(tr("ui_descargar_todas_las_alternativas_9b683b54")) },
                                onClick = {
                                    close()
                                    onDownloadVariants()
                                }
                            )
                            DropdownMenuItem(
                                text = { Text(tr("ui_eliminar_caratula_d0e557eb"), color = MaterialTheme.colorScheme.error) },
                                onClick = {
                                    close()
                                    onDelete()
                                }
                            )
                        }
                    }
                }
            }
        },
        confirmButton = {
            if (!pending && cover == null) {
                Button(onClick = onDownload) {
                    Text(if (entry.download != null) tr("ui_reintentar_adec7b4f") else tr("ui_descargar_caratula_96e9531a"))
                }
            } else {
                TextButton(onClick = onClose) { Text(tr("ui_cerrar_4b0816bb")) }
            }
        },
        dismissButton = {
            if (!pending && cover == null) TextButton(onClick = onClose) { Text(tr("ui_cerrar_4b0816bb")) }
        }
    )
}

@Composable
private fun CoverCarousel(
    entry: CoverEntry,
    cover: DownloadedCover,
    previews: CoverPreviewCache,
    pending: Boolean,
    onDownload: suspend (RemoteCoverOption) -> String?,
    onPin: (CoverVariant?) -> Unit
) {
    val title = entry.title.copy(titleId = cover.titleId)
    val saved = cover.variants
        .filterNot { it.path == cover.originalPath }
        .associateBy { CoverOption(it.type, it.region) }
    val initialOptions = remember(title) { saved.keys.toList() }
    val remote = remember(title) { mutableStateListOf<RemoteCoverOption>() }
    var searchAttempt by remember(title) { mutableStateOf(0) }
    var searching by remember(title) { mutableStateOf(true) }
    var searchError by remember(title) { mutableStateOf<String?>(null) }
    LaunchedEffect(title, searchAttempt, pending) {
        if (pending) {
            searching = false
            return@LaunchedEffect
        }
        searching = true
        searchError = null
        val known = cover.variants.map { CoverOption(it.type, it.region) }.toSet() + remote.map { it.option }
        try {
            val options = discoverRemoteCoverOptions(title, known).iterator()
            while (true) {
                val next = runInterruptible(Dispatchers.IO) {
                    if (options.hasNext()) options.next() else null
                } ?: break
                remote.add(next)
            }
        } catch (error: kotlinx.coroutines.CancellationException) {
            throw error
        } catch (_: Exception) {
            searchError = tr("ui_no_se_pudieron_cargar_64c9f07c")
        } finally {
            searching = false
        }
    }

    val pages = listOf(null) + (initialOptions + remote.map { it.option } + saved.keys).distinct()
    val initialPage = remember(title) {
        saved.entries.firstOrNull { it.value.path == cover.pinnedVariantPath }
            ?.key?.let { pages.indexOf(it) }?.coerceAtLeast(0) ?: 0
    }
    val pager = rememberPagerState(initialPage = initialPage) { pages.size }
    val scope = rememberCoroutineScope()
    var downloading by remember(title) { mutableStateOf<CoverOption?>(null) }
    var downloadError by remember(title) { mutableStateOf<String?>(null) }
    val original = entry.copy(saved = cover.copy(path = cover.originalPath, bytes = cover.originalBytes))

    val selected = remember(title) { mutableStateListOf<CoverOption>() }
    val visible = pages.getOrNull(pager.currentPage)
    val current = remote.firstOrNull { it.option == visible && it.option !in saved }
    val requested = if (selected.isEmpty()) listOfNotNull(current)
        else remote.filter { it.option in selected && it.option !in saved }
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        if (current != null) {
            Checkbox(checked = current.option in selected, enabled = !pending && downloading == null,
                onCheckedChange = { checked ->
                    if (checked) selected.add(current.option) else selected.remove(current.option)
                })
            Text(tr("ui_seleccionar_2b83192b"))
        }
        androidx.compose.foundation.layout.Spacer(Modifier.weight(1f))
        Button(enabled = requested.isNotEmpty() && !pending && downloading == null, onClick = {
            downloading = requested.first().option
            downloadError = null
            scope.launch {
                try {
                    val errors = mutableListOf<String>()
                    for (candidate in requested) {
                        downloading = candidate.option
                        val error = onDownload(candidate)
                        if (error == null) selected.remove(candidate.option) else errors.add(error)
                    }
                    downloadError = errors.distinct().joinToString("\n").ifBlank { null }
                } finally {
                    downloading = null
                }
            }
        }) { Text(if (selected.isEmpty()) tr("ui_descargar_visible_4e3942e2") else tr("ui_descargar_957bc773") + requested.size + ")") }
    }

    HorizontalPager(
        state = pager,
        modifier = Modifier.fillMaxWidth(),
        pageSpacing = 8.dp,
        contentPadding = androidx.compose.foundation.layout.PaddingValues(horizontal = if (pages.size > 1) 30.dp else 0.dp),
        key = { index -> pages[index]?.let { "${it.type}-${it.region}" } ?: "original" }
    ) { page ->
        val option = pages[page]
        val variant = saved[option]
        val candidate = remote.firstOrNull { it.option == option }
        val pinned = variant != null && variant.path == cover.pinnedVariantPath ||
            option == null && (cover.pinnedVariantPath == null || cover.pinnedVariantPath == cover.originalPath)

        Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth().heightIn(min = 48.dp),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Column(Modifier.weight(1f)) {
                    Text(
                        if (option == null) tr("ui_original_c0a8060f") else coverOptionLabel(option),
                        style = MaterialTheme.typography.titleSmall
                    )
                    when {
                        pinned -> Text(tr("ui_principal_f3b86b13"), style = MaterialTheme.typography.labelSmall)
                        variant != null -> Text(tr("ui_descargada_c000cf67"), style = MaterialTheme.typography.labelSmall)
                        downloading == option && option != null ->
                            Text(tr("ui_descargando_520107ea"), style = MaterialTheme.typography.labelSmall)
                    }
                }
                if ((variant != null || option == null) && !pinned && !pending) {
                    IconButton(onClick = { onPin(variant) }) {
                        CoverActionIcon(
                            CoverGlyph.PIN,
                            if (option == null) tr("ui_restaurar_caratula_original_47cadebe") else tr("ui_fijar_como_caratula_principal_9c37e7c3")
                        )
                    }
                } else if (pinned) {
                    Box(Modifier.size(48.dp), contentAlignment = Alignment.Center) {
                        CoverActionIcon(CoverGlyph.PIN, null)
                    }
                }
            }

            val artModifier = Modifier.fillMaxWidth().height(220.dp)
            when {
                option == null -> CoverArt(original, previews, artModifier)
                variant != null -> CoverArt(entry, previews, artModifier, variant)
                candidate != null -> RemoteAlternativeArt(candidate, artModifier)
            }
        }
    }
    if (pages.size > 1) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            TextButton(
                enabled = pager.currentPage > 0,
                onClick = { scope.launch { pager.animateScrollToPage(pager.currentPage - 1) } }
            ) { Text(tr("ui_anterior_d97f1097")) }
            Text(tr("ui_de_8188d873", pager.currentPage + 1, pages.size), style = MaterialTheme.typography.labelSmall)
            TextButton(
                enabled = pager.currentPage < pages.lastIndex,
                onClick = { scope.launch { pager.animateScrollToPage(pager.currentPage + 1) } }
            ) { Text(tr("ui_siguiente_c4d83a3b")) }
        }
    }
    if (searching) {
        Text(tr("ui_buscando_alternativas_e8f1ec0e"), style = MaterialTheme.typography.labelSmall)
    } else if (searchError != null) {
        Text(searchError.orEmpty(), color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall)
        TextButton(onClick = { searchAttempt++ }) { Text(tr("ui_reintentar_busqueda_07460ded")) }
    } else if (pages.size == 1 && !pending) {
        Text(tr("ui_sin_alternativas_disponibles_d88ccd85"), style = MaterialTheme.typography.bodySmall)
    }
    downloadError?.let { Text(it, color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.bodySmall) }
}

private fun coverOptionLabel(option: CoverOption): String {
    val type = when (option.type) {
        "cover" -> tr("ui_frontal_de2f88e7")
        "cover3D" -> "3D"
        "coverM" -> tr("ui_frontal_mediana_92b250c7")
        "coverHQ" -> tr("ui_frontal_hq_cb4acf44")
        "coverfull" -> tr("ui_completa_1f4e9341")
        "coverfullM" -> tr("ui_completa_mediana_32f2a71d")
        "coverfullHQ" -> tr("ui_completa_hq_ca06102f")
        else -> option.type
    }
    return "$type · ${option.region}"
}

@Composable
private fun RemoteAlternativeArt(option: RemoteCoverOption, modifier: Modifier) {
    val artwork by produceState<CoverArtwork>(CoverArtwork.Loading, option) {
        value = runInterruptible(Dispatchers.IO) { loadRemoteCoverOption(option) }
            ?.let { CoverArtwork.Ready(it) } ?: CoverArtwork.Unavailable
    }
    Box(
        modifier.clip(MaterialTheme.shapes.medium).background(MaterialTheme.colorScheme.surfaceVariant),
        contentAlignment = Alignment.Center
    ) {
        when (val state = artwork) {
            CoverArtwork.Loading -> CoverSkeleton()
            CoverArtwork.Unavailable -> Text(tr("ui_vista_previa_no_disponible_4aab5606"), style = MaterialTheme.typography.labelSmall)
            is CoverArtwork.Ready -> Image(
                state.bitmap,
                contentDescription = coverOptionLabel(option.option),
                modifier = Modifier.fillMaxSize(),
                contentScale = ContentScale.Fit
            )
        }
    }
}

private enum class CoverGlyph { MORE, DOWNLOAD, PIN, FILTER }

@Composable
private fun CoverActionIcon(
    glyph: CoverGlyph,
    label: String?,
    tint: Color = MaterialTheme.colorScheme.onSurface
) {
    val color = tint
    Canvas(Modifier.size(24.dp).then(
        if (label == null) Modifier else Modifier.semantics { contentDescription = label }
    )) {
        val unit = size.width / 24f
        fun point(x: Float, y: Float) = Offset(x * unit, y * unit)
        fun line(x1: Float, y1: Float, x2: Float, y2: Float) =
            drawLine(color, point(x1, y1), point(x2, y2), 2f * unit, StrokeCap.Round)
        when (glyph) {
            CoverGlyph.MORE -> (5..19 step 7).forEach { y -> drawCircle(color, 1.7f * unit, point(12f, y.toFloat())) }
            CoverGlyph.FILTER -> {
                line(4f, 6f, 20f, 6f)
                line(4f, 6f, 10f, 13f)
                line(20f, 6f, 14f, 13f)
                line(10f, 13f, 10f, 19f)
                line(14f, 13f, 14f, 17f)
                line(10f, 19f, 14f, 17f)
            }
            CoverGlyph.DOWNLOAD -> {
                line(12f, 4f, 12f, 15f)
                line(7f, 10f, 12f, 15f)
                line(17f, 10f, 12f, 15f)
                line(5f, 20f, 19f, 20f)
            }
            CoverGlyph.PIN -> {
                val pin = Path().apply {
                    moveTo(7f * unit, 4f * unit)
                    lineTo(17f * unit, 4f * unit)
                    lineTo(15f * unit, 6f * unit)
                    lineTo(15f * unit, 11f * unit)
                    lineTo(18f * unit, 14f * unit)
                    lineTo(18f * unit, 16f * unit)
                    lineTo(6f * unit, 16f * unit)
                    lineTo(6f * unit, 14f * unit)
                    lineTo(9f * unit, 11f * unit)
                    lineTo(9f * unit, 6f * unit)
                    close()
                }
                drawPath(pin, color)
                line(12f, 16f, 12f, 21f)
            }
        }
    }
}
