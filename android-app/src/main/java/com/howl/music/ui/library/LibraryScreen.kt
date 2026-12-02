package com.howl.music.ui.library

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LifecycleEventEffect
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel
import com.howl.music.data.db.LibraryRow
import com.howl.music.ui.components.AlbumArt
import com.howl.music.ui.components.HowlButton
import com.howl.music.ui.theme.HowlGlass
import com.howl.music.ui.theme.HowlSpacing
import com.howl.music.ui.theme.drawGlassOrbit

@Composable
internal fun LibraryScreen(
    onPlay: (LibraryRow) -> Unit,
    onPlayNext: (LibraryRow) -> Unit,
    onScan: () -> Unit,
    nowPlayingUri: String? = null,
    isPlaying: Boolean = false,
    model: LibraryViewModel = viewModel(),
) {
    val query by model.query.collectAsStateWithLifecycle()
    val sectionName by model.section.collectAsStateWithLifecycle()
    val descending by model.descending.collectAsStateWithLifecycle()
    val group by model.groupTitle.collectAsStateWithLifecycle()
    val result by model.results.collectAsStateWithLifecycle()
    val section = LibrarySection.valueOf(sectionName)
    BackHandler(enabled = group.isNotEmpty(), onBack = model::backToGroups)
    LifecycleEventEffect(Lifecycle.Event.ON_RESUME) { model.retry() }

    LibraryContent(
        query = query,
        section = section,
        descending = descending,
        group = group,
        result = result,
        nowPlayingUri = nowPlayingUri,
        isPlaying = isPlaying,
        onPlay = onPlay,
        onPlayNext = onPlayNext,
        onScan = onScan,
        onSearch = model::search,
        onSelect = model::select,
        onToggleSort = model::toggleSort,
        onBack = model::backToGroups,
        onRetry = model::retry,
        onLoadMore = model::loadMore,
        onOpenGroup = model::openGroup,
    )
}

@Composable
internal fun LibraryContent(
    query: String,
    section: LibrarySection,
    descending: Boolean,
    group: String,
    result: LibraryResults,
    onPlay: (LibraryRow) -> Unit,
    onPlayNext: (LibraryRow) -> Unit,
    onScan: () -> Unit,
    onSearch: (String) -> Unit,
    onSelect: (LibrarySection) -> Unit,
    onToggleSort: () -> Unit,
    onBack: () -> Unit,
    onRetry: () -> Unit,
    onLoadMore: () -> Unit,
    onOpenGroup: (LibraryRow) -> Unit,
    nowPlayingUri: String? = null,
    isPlaying: Boolean = false,
) {
    val showsTracks = section == LibrarySection.Tracks || group.isNotEmpty()
    val colors = MaterialTheme.colorScheme
    LazyColumn(
        modifier = Modifier.fillMaxSize(),
        contentPadding = PaddingValues(
            horizontal = HowlSpacing.Small,
            vertical = HowlSpacing.ExtraSmall,
        ),
        verticalArrangement = Arrangement.spacedBy(HowlSpacing.ExtraSmall),
    ) {
        item(key = "library-controls") {
            Column(verticalArrangement = Arrangement.spacedBy(HowlSpacing.Small)) {
                Row(
                    Modifier.fillMaxWidth().padding(top = HowlSpacing.ExtraSmall),
                    horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    OrbitMark(Modifier.size(28.dp).clearAndSetSemantics {})
                    Text(
                        "Library",
                        style = MaterialTheme.typography.titleLarge,
                        modifier = Modifier.weight(1f).semantics { heading() },
                    )
                    HowlButton("Scan music", onScan, primary = false)
                }
                HowlGlass(
                    shape = MaterialTheme.shapes.large,
                    tint = colors.surface.copy(alpha = 0.72f),
                    frost = true,
                    elevation = 8.dp,
                ) {
                    Row(
                        Modifier.fillMaxWidth().selectableGroup().padding(HowlSpacing.ExtraSmall),
                        horizontalArrangement = Arrangement.spacedBy(HowlSpacing.ExtraSmall),
                    ) {
                        for (tab in LibrarySection.entries) {
                            val selected = tab == section
                            Box(
                                Modifier.weight(1f)
                                    .heightIn(min = HowlSpacing.TouchTarget)
                                    .clip(MaterialTheme.shapes.medium)
                                    .background(if (selected) colors.primaryContainer else Color.Transparent)
                                    .selectable(selected, role = Role.Tab, onClick = { onSelect(tab) })
                                    .padding(horizontal = HowlSpacing.Small),
                                contentAlignment = Alignment.Center,
                            ) {
                                Text(
                                    tab.label,
                                    style = MaterialTheme.typography.labelLarge,
                                    color = if (selected) colors.onPrimaryContainer else colors.onSurfaceVariant,
                                )
                            }
                        }
                    }
                }
                if (group.isNotEmpty()) {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                    ) {
                        HowlButton("Back", onBack, primary = false)
                        Text(
                            group,
                            style = MaterialTheme.typography.titleLarge,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                    }
                }
                Row(
                    Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    OutlinedTextField(
                        value = query,
                        onValueChange = onSearch,
                        label = { Text("Search ${if (showsTracks) "tracks" else section.label.lowercase()}") },
                        singleLine = true,
                        modifier = Modifier.weight(1f),
                        shape = MaterialTheme.shapes.medium,
                        colors = OutlinedTextFieldDefaults.colors(
                            focusedContainerColor = colors.surface.copy(alpha = 0.72f),
                            unfocusedContainerColor = colors.surface.copy(alpha = 0.55f),
                            disabledContainerColor = colors.surface.copy(alpha = 0.35f),
                            focusedBorderColor = colors.primary,
                            unfocusedBorderColor = colors.outlineVariant,
                            cursorColor = colors.primary,
                            focusedLabelColor = colors.primary,
                            unfocusedLabelColor = colors.onSurfaceVariant,
                        ),
                    )
                    HowlButton(if (descending) "Z–A" else "A–Z", onToggleSort, primary = false)
                }
            }
        }
        when (val data = result) {
            LibraryResults.Loading -> item {
                LibraryNotice(
                    title = "Loading library",
                    detail = "Reading tracks, albums, and artists.",
                ) {
                    CircularProgressIndicator(color = colors.primary)
                }
            }
            LibraryResults.Error -> item {
                LibraryNotice(
                    title = "Could not load the library.",
                    detail = "The index didn’t open. Try again.",
                ) {
                    HowlButton("Retry", onRetry)
                }
            }
            is LibraryResults.Loaded -> {
                if (data.rows.isEmpty()) {
                    item {
                        LibraryNotice(
                            title = when {
                                query.isNotBlank() -> "No results"
                                showsTracks -> "Nothing to play yet"
                                else -> "No ${section.label.lowercase()}"
                            },
                            detail = when {
                                query.isNotBlank() -> "No results for “$query”."
                                showsTracks -> "Scan music to index WAV, FLAC, or MP3."
                                else -> "No ${section.label.lowercase()} found."
                            },
                        )
                    }
                } else {
                    items(data.rows, key = { it.id }) { row ->
                        val current = showsTracks && nowPlayingUri != null && row.uri == nowPlayingUri
                        LibraryItem(
                            row = row,
                            onPlayNext = if (showsTracks) onPlayNext else null,
                            onClick = if (showsTracks) onPlay else onOpenGroup,
                            current = current,
                            isPlaying = current && isPlaying,
                        )
                    }
                    if (data.hasMore) item { HowlButton("Load more", onLoadMore, primary = false) }
                }
            }
        }
    }
}

@Composable
private fun LibraryNotice(title: String, detail: String, action: (@Composable () -> Unit)? = null) {
    val colors = MaterialTheme.colorScheme
    HowlGlass(
        modifier = Modifier.fillMaxWidth().padding(top = HowlSpacing.Small),
        tint = colors.surface.copy(alpha = 0.8f),
        frost = true,
    ) {
        Column(
            Modifier.fillMaxWidth().padding(HowlSpacing.Medium),
            verticalArrangement = Arrangement.spacedBy(HowlSpacing.ExtraSmall),
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            OrbitMark(Modifier.size(56.dp).clearAndSetSemantics {})
            Text(title, style = MaterialTheme.typography.titleMedium)
            Text(detail, style = MaterialTheme.typography.bodyMedium, color = colors.onSurfaceVariant)
            action?.invoke()
        }
    }
}

@Composable
private fun OrbitMark(modifier: Modifier = Modifier) {
    val colors = MaterialTheme.colorScheme
    Canvas(modifier) {
        drawGlassOrbit(18f, colors.primary, colors.secondary, colors.tertiary, colors.surfaceContainerLowest)
    }
}

@Composable
private fun LibraryItem(
    row: LibraryRow,
    onPlayNext: ((LibraryRow) -> Unit)?,
    onClick: (LibraryRow) -> Unit,
    current: Boolean,
    isPlaying: Boolean,
) {
    val colors = MaterialTheme.colorScheme
    HowlGlass(
        modifier = Modifier.fillMaxWidth(),
        shape = MaterialTheme.shapes.large,
        tint = if (current) colors.primaryContainer.copy(alpha = 0.92f) else colors.surface.copy(alpha = 0.74f),
        contentColor = if (current) colors.onPrimaryContainer else colors.onSurface,
        elevation = if (current) 4.dp else 1.dp,
    ) {
        Row(
            Modifier.fillMaxWidth()
                .heightIn(min = HowlSpacing.TouchTarget)
                .semantics { if (current) stateDescription = if (isPlaying) "Playing" else "Paused" }
                .clickable(onClickLabel = if (onPlayNext != null) "Play" else "Browse") { onClick(row) }
                .padding(horizontal = HowlSpacing.Small, vertical = HowlSpacing.ExtraSmall),
            horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            AlbumArt(row.uri, 40.dp, Modifier.clip(MaterialTheme.shapes.small))
            Column(Modifier.weight(1f)) {
                Text(row.title, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
                val meta = listOfNotNull(row.artist, row.album).joinToString(" · ")
                val subtitle = when {
                    current && meta.isNotEmpty() -> "${if (isPlaying) "Playing" else "Paused"} · $meta"
                    current -> if (isPlaying) "Playing" else "Paused"
                    else -> meta
                }
                if (subtitle.isNotEmpty()) {
                    Text(
                        subtitle,
                        style = MaterialTheme.typography.bodySmall,
                        color = if (current) colors.primary else colors.onSurfaceVariant,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
            if (onPlayNext == null) {
                Text("›", color = if (current) colors.onPrimaryContainer else colors.onSurfaceVariant)
            } else {
                HowlButton(
                    "Play next",
                    { onPlayNext(row) },
                    modifier = Modifier.semantics { contentDescription = "Play ${row.title} next" },
                    primary = false,
                )
            }
        }
    }
}
