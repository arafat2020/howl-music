package com.howl.music.ui.nav

import androidx.compose.animation.EnterTransition
import androidx.compose.animation.ExitTransition
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInVertically
import androidx.compose.animation.slideOutVertically
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.invisibleToUser
import androidx.compose.ui.semantics.semantics
import androidx.media3.common.util.UnstableApi
import androidx.navigation.NavGraph.Companion.findStartDestination
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.currentBackStackEntryAsState
import androidx.navigation.compose.rememberNavController
import com.howl.music.bridge.AnalysisSnapshot
import com.howl.music.media.PlaybackQueue.Action
import com.howl.music.media.PlaybackOutputDiagnostics
import com.howl.music.ui.components.HowlButton
import com.howl.music.ui.settings.DiagnosticsScreen
import com.howl.music.ui.visualizer.VisualizerScreen
import com.howl.music.ui.queue.QueueScreen
import com.howl.music.ui.queue.QueueUiState
import com.howl.music.data.db.LibraryRow
import com.howl.music.ui.library.LibraryScreen
import com.howl.music.ui.eq.EqualizerScreen
import com.howl.music.ui.eq.EqualizerViewModel
import com.howl.music.ui.player.MiniPlayer
import com.howl.music.ui.player.NowPlayingScreen
import com.howl.music.ui.theme.HowlMotion
import com.howl.music.ui.theme.LocalMotionMode
import com.howl.music.ui.theme.MotionMode
import com.howl.music.ui.player.PlaybackUiState
import com.howl.music.ui.theme.HowlGlass
import com.howl.music.ui.theme.HowlSpacing
import com.howl.music.ui.theme.HowlTheme
import androidx.compose.ui.tooling.preview.Preview
import com.howl.music.ui.library.LibraryContent
import com.howl.music.ui.library.LibraryResults
import com.howl.music.ui.library.LibrarySection
import com.howl.music.ui.player.RepeatUiMode

private enum class Tab(val route: String, val label: String) {
    Library("library", "Library"),
    Equalizer("eq", "EQ"),
    Settings("settings", "Settings"),
}

private const val NOW_PLAYING = "now-playing"
private const val QUEUE = "queue"
private const val VISUALIZER = "visualizer"
private const val DIAGNOSTICS = "diagnostics"

@UnstableApi
@Composable
internal fun HowlNavHost(
    playback: PlaybackUiState,
    readAnalysis: suspend () -> AnalysisSnapshot,
    readOutputDiagnostics: suspend () -> PlaybackOutputDiagnostics?,
    equalizer: EqualizerViewModel,
    onToggle: () -> Unit,
    onPlayTrack: (LibraryRow) -> Unit,
    onPlayNext: (LibraryRow) -> Unit,
    queue: QueueUiState,
    queueMessage: String?,
    onQueueMessageShown: () -> Unit,
    onQueueEdit: (Action, String, String) -> Unit,
    onScan: () -> Unit,
    onSeek: (String, Long) -> Unit,
    onSkipBack: () -> Unit,
    onSkipForward: () -> Unit,
    onCycleRepeat: () -> Unit,
    onToggleShuffle: () -> Unit,
    reduceMotionPreference: Boolean,
    onReduceMotionChange: (Boolean) -> Unit,
    readPositionMs: () -> Long,
    debugTools: (@Composable ColumnScope.() -> Unit)? = null,
) {
    val nav = rememberNavController()
    val entry by nav.currentBackStackEntryAsState()
    val route = entry?.destination?.route ?: Tab.Library.route
    val activeRoute by rememberUpdatedState(route)
    val motion by rememberUpdatedState(LocalMotionMode.current)
    val savedMotionPreference by rememberUpdatedState(reduceMotionPreference)
    val snackbar = remember { SnackbarHostState() }
    LaunchedEffect(queueMessage) {
        if (queueMessage != null) {
            snackbar.showSnackbar(queueMessage)
            onQueueMessageShown()
        }
    }
    Scaffold(
        containerColor = Color.Transparent,
        contentColor = MaterialTheme.colorScheme.onBackground,
        snackbarHost = { SnackbarHost(snackbar) },
        bottomBar = {
            if (route != NOW_PLAYING && route != QUEUE && route != VISUALIZER && route != DIAGNOSTICS) {
                Column {
                    MiniPlayer(
                        playback = playback,
                        readPositionMs = readPositionMs,
                        onToggle = onToggle,
                        onSkipForward = onSkipForward,
                        onExpand = { nav.navigate(NOW_PLAYING) { launchSingleTop = true } },
                        modifier = Modifier.padding(horizontal = HowlSpacing.Small, vertical = HowlSpacing.ExtraSmall),
                    )
                    Tabs(route) { tab ->
                        if (route != tab.route) {
                            nav.navigate(tab.route) {
                                popUpTo(nav.graph.findStartDestination().id) { saveState = true }
                                launchSingleTop = true
                                restoreState = true
                            }
                        }
                    }
                }
            }
        },
    ) { padding ->
        NavHost(
            navController = nav,
            startDestination = Tab.Library.route,
            modifier = Modifier.fillMaxSize().padding(padding),
            enterTransition = {
                val from = initialState.destination.route
                val to = targetState.destination.route
                when {
                    motion == MotionMode.Off || !isPlayerExpansion(from, to) -> EnterTransition.None
                    motion == MotionMode.Reduced -> fadeIn(HowlMotion.reducedFade())
                    to == NOW_PLAYING -> fadeIn(HowlMotion.fade()) +
                        slideInVertically(HowlMotion.settle()) { it / 12 }
                    else -> fadeIn(HowlMotion.fade())
                }
            },
            exitTransition = {
                val from = initialState.destination.route
                val to = targetState.destination.route
                when {
                    motion == MotionMode.Off || !isPlayerExpansion(from, to) -> ExitTransition.None
                    motion == MotionMode.Reduced -> fadeOut(HowlMotion.reducedFade())
                    from == NOW_PLAYING -> fadeOut(HowlMotion.fade()) +
                        slideOutVertically(HowlMotion.settle()) { it / 12 }
                    else -> fadeOut(HowlMotion.fade())
                }
            },
        ) {
            fun page(path: String, content: @Composable () -> Unit) {
                composable(path) {
                    val visibility = if (activeRoute == path) Modifier else
                        Modifier.clearAndSetSemantics { invisibleToUser() }
                    Box(Modifier.fillMaxSize().then(visibility)) { content() }
                }
            }
            page(Tab.Library.route) {
                LibraryScreen(
                    onPlay = onPlayTrack,
                    onPlayNext = onPlayNext,
                    onScan = onScan,
                    nowPlayingUri = playback.artworkTrackUri,
                    isPlaying = playback.isPlaying,
                )
            }
            page(Tab.Equalizer.route) {
                EqualizerScreen(equalizer, readOutputDiagnostics)
            }
            page(Tab.Settings.route) {
                Destination("Settings") {
                    val reduceMotion = savedMotionPreference
                    HowlGlass(
                        modifier = Modifier.fillMaxWidth(),
                        tint = MaterialTheme.colorScheme.surface.copy(alpha = 0.8f),
                        frost = true,
                    ) {
                        Column(
                            Modifier.fillMaxWidth().padding(HowlSpacing.Large),
                            verticalArrangement = Arrangement.spacedBy(HowlSpacing.Medium),
                        ) {
                            Row(
                                modifier = Modifier.fillMaxWidth().heightIn(min = HowlSpacing.TouchTarget)
                                    .toggleable(reduceMotion, role = Role.Switch, onValueChange = onReduceMotionChange),
                                horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Medium),
                                verticalAlignment = Alignment.CenterVertically,
                            ) {
                                Text("Reduce motion", modifier = Modifier.weight(1f))
                                Switch(checked = reduceMotion, onCheckedChange = null)
                            }
                            if (LocalMotionMode.current == MotionMode.Off) {
                                Text("Android animations are off", color = MaterialTheme.colorScheme.onSurfaceVariant)
                            }
                            HowlButton(
                                "Output diagnostics",
                                { nav.navigate(DIAGNOSTICS) { launchSingleTop = true } },
                                primary = false,
                            )
                            debugTools?.invoke(this)
                        }
                    }
                }
            }
            page(NOW_PLAYING) {
                NowPlayingScreen(
                    playback = playback,
                    readPositionMs = readPositionMs,
                    onToggle = onToggle,
                    onSeek = onSeek,
                    onSkipBack = onSkipBack,
                    onSkipForward = onSkipForward,
                    onCycleRepeat = onCycleRepeat,
                    onToggleShuffle = onToggleShuffle,
                    onBack = { nav.popBackStack() },
                    onQueue = { nav.navigate(QUEUE) { launchSingleTop = true } },
                    onVisualizer = { nav.navigate(VISUALIZER) { launchSingleTop = true } },
                )
            }
            page(DIAGNOSTICS) {
                DiagnosticsScreen(playback.mediaId, readOutputDiagnostics, onBack = { nav.popBackStack() })
            }
            page(VISUALIZER) {
                VisualizerScreen(
                    playback, readAnalysis, onToggle,
                    onBack = { nav.popBackStack() },
                )
            }
            page(QUEUE) {
                QueueScreen(queue, onBack = { nav.popBackStack() }, onEdit = onQueueEdit)
            }
        }
    }
}

@Preview(name = "Home", widthDp = 393, heightDp = 852)
@Composable
internal fun HomePreview() {
    HowlTheme {
        Column(Modifier.fillMaxSize()) {
            Box(Modifier.weight(1f)) {
                LibraryContent(
                    query = "",
                    section = LibrarySection.Tracks,
                    descending = false,
                    group = "",
                    result = LibraryResults.Loaded(previewTracks, hasMore = false),
                    onPlay = {},
                    onPlayNext = {},
                    onScan = {},
                    onSearch = {},
                    onSelect = {},
                    onToggleSort = {},
                    onBack = {},
                    onRetry = {},
                    onLoadMore = {},
                    onOpenGroup = {},
                    nowPlayingUri = previewPlayback.artworkTrackUri,
                    isPlaying = previewPlayback.isPlaying,
                )
            }
            MiniPlayer(
                playback = previewPlayback,
                readPositionMs = { 86_000 },
                onToggle = {},
                onSkipForward = {},
                onExpand = {},
                modifier = Modifier.padding(horizontal = HowlSpacing.Small, vertical = HowlSpacing.ExtraSmall),
            )
            Tabs(Tab.Library.route) {}
        }
    }
}

@Preview(name = "Now playing", widthDp = 393, heightDp = 852)
@Composable
internal fun NowPlayingPreview() {
    HowlTheme {
        NowPlayingScreen(
            playback = previewPlayback,
            readPositionMs = { 86_000 },
            onToggle = {},
            onSeek = { _, _ -> },
            onSkipBack = {},
            onSkipForward = {},
            onCycleRepeat = {},
            onToggleShuffle = {},
            onBack = {},
            onQueue = {},
            onVisualizer = {},
        )
    }
}

@Preview(name = "Mini player", widthDp = 393, heightDp = 220)
@Composable
internal fun MiniPlayerPreview() {
    HowlTheme {
        Box(Modifier.fillMaxSize(), contentAlignment = Alignment.BottomCenter) {
            MiniPlayer(
                playback = previewPlayback,
                readPositionMs = { 86_000 },
                onToggle = {},
                onSkipForward = {},
                onExpand = {},
                modifier = Modifier.padding(HowlSpacing.Large),
            )
        }
    }
}

private val previewTracks = listOf(
    LibraryRow(1, "Midnight Circuit", "preview://midnight", "Nova Kite", "Glasshouse"),
    LibraryRow(2, "Soft Static", null, "Nova Kite", "Glasshouse"),
    LibraryRow(3, "Orange Hour", null, "Lumen Park", "Afterglow"),
    LibraryRow(4, "Low Orbit", null, "Lumen Park", "Afterglow"),
)

private val previewPlayback = PlaybackUiState(
    mediaId = "1",
    artist = "Nova Kite",
    durationMs = 214_000,
    hasPreviousTrack = true,
    hasNextTrack = true,
    canSkipBack = true,
    canSkipForward = true,
    title = "Midnight Circuit",
    artworkTrackUri = "preview://midnight",
    status = "Playing",
    playRequested = true,
    canToggle = true,
    canSeek = true,
    isPlaying = true,
    positionMs = 86_000,
    repeatMode = RepeatUiMode.All,
    shuffleEnabled = false,
    canSetRepeat = true,
    canSetShuffle = true,
    upcomingCount = 3,
)

private fun isPlayerExpansion(from: String?, to: String?): Boolean =
    (from == NOW_PLAYING && Tab.entries.any { it.route == to }) ||
        (to == NOW_PLAYING && Tab.entries.any { it.route == from })

@Composable
private fun Tabs(route: String, onSelect: (Tab) -> Unit) {
    val colors = MaterialTheme.colorScheme
    HowlGlass(
        modifier = Modifier.fillMaxWidth().padding(
            start = HowlSpacing.Small, end = HowlSpacing.Small, bottom = HowlSpacing.ExtraSmall,
        ),
        tint = colors.surface.copy(alpha = 0.78f),
        frost = true,
        elevation = 12.dp,
    ) {
        Row(
            modifier = Modifier.fillMaxWidth().selectableGroup().padding(HowlSpacing.ExtraSmall),
            horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
        ) {
            for (tab in Tab.entries) {
                val active = route == tab.route
                Column(
                    modifier = Modifier.weight(1f)
                        .heightIn(min = HowlSpacing.TouchTarget)
                        .clip(MaterialTheme.shapes.medium)
                        .background(if (active) colors.primaryContainer else Color.Transparent)
                        .selectable(active, role = Role.Tab, onClick = { onSelect(tab) }),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(2.dp, Alignment.CenterVertically),
                ) {
                    TabMark(tab)
                    Text(
                        tab.label,
                        style = MaterialTheme.typography.labelMedium,
                        color = if (active) colors.onPrimaryContainer else colors.onSurfaceVariant,
                    )
                }
            }
        }
    }
}

@Composable
private fun TabMark(tab: Tab) {
    val tint = LocalContentColor.current
    Canvas(Modifier.size(18.dp)) {
        val stroke = 1.65.dp.toPx()
        fun point(x: Float, y: Float) = Offset(size.width * x, size.height * y)
        fun line(x1: Float, y1: Float, x2: Float, y2: Float) {
            drawLine(tint, point(x1, y1), point(x2, y2), stroke, StrokeCap.Round)
        }
        when (tab) {
            Tab.Library -> {
                for (x in listOf(0.21f, 0.42f, 0.62f)) line(x, 0.19f, x, 0.82f)
                line(0.75f, 0.19f, 0.9f, 0.82f)
            }
            Tab.Equalizer -> {
                for ((x, height) in listOf(0.24f to 0.36f, 0.5f to 0.76f, 0.76f to 0.52f)) {
                    line(x, 0.5f - height / 2, x, 0.5f + height / 2)
                }
            }
            Tab.Settings -> {
                drawCircle(tint, size.minDimension * 0.28f, style = Stroke(stroke))
                for ((x, y) in listOf(0f to 1f, 1f to 0f, 0f to -1f, -1f to 0f)) {
                    line(0.5f + x * 0.28f, 0.5f + y * 0.28f, 0.5f + x * 0.43f, 0.5f + y * 0.43f)
                }
                drawCircle(tint, size.minDimension * 0.073f)
            }
        }
    }
}

@Composable
private fun Destination(title: String, content: @Composable ColumnScope.() -> Unit) {
    Column(
        modifier = Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(HowlSpacing.Screen),
        verticalArrangement = Arrangement.spacedBy(HowlSpacing.Medium),
    ) {
        Text(title, style = MaterialTheme.typography.displayMedium, modifier = Modifier.semantics { heading() })
        content()
    }
}
