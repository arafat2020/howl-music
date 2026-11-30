package com.howl.music.ui.player

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.repeatOnLifecycle
import com.howl.music.ui.components.AlbumArt
import com.howl.music.ui.components.HowlIconButton
import com.howl.music.ui.theme.HowlSpacing
import kotlinx.coroutines.delay

internal data class PlaybackUiState(
    val mediaId: String? = null,
    val artist: String? = null,
    val durationMs: Long = 0,
    val hasPreviousTrack: Boolean = false,
    val hasNextTrack: Boolean = false,
    val canSkipBack: Boolean = false,
    val canSkipForward: Boolean = false,
    val title: String? = null,
    val artworkTrackUri: String? = null,
    val status: String = "Connecting to playback service",
    val playRequested: Boolean = false,
    val canToggle: Boolean = false,
    val canSeek: Boolean = false,
    val isPlaying: Boolean = false,
    val positionMs: Long = 0,
    val repeatMode: RepeatUiMode = RepeatUiMode.Off,
    val shuffleEnabled: Boolean = false,
    val canSetRepeat: Boolean = false,
    val canSetShuffle: Boolean = false,
    val upcomingCount: Int = 0,
)

@Composable
internal fun MiniPlayer(
    playback: PlaybackUiState,
    readPositionMs: () -> Long,
    onToggle: () -> Unit,
    onSkipForward: () -> Unit,
    onExpand: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val colors = MaterialTheme.colorScheme
    val subtitle = when {
        playback.status !in listOf("Playing", "Paused", "Idle", "Ended", "Loading track") &&
            playback.mediaId != null -> playback.status
        !playback.artist.isNullOrBlank() -> playback.artist
        playback.upcomingCount > 0 -> "${playback.upcomingCount} up next"
        else -> playback.status
    }
    Surface(
        modifier = modifier.fillMaxWidth(),
        shape = MaterialTheme.shapes.large,
        color = colors.surfaceContainer,
        border = BorderStroke(1.dp, colors.outlineVariant.copy(alpha = 0.65f)),
    ) {
        Column {
            MiniProgress(playback, readPositionMs)
            BoxWithConstraints(
                Modifier.fillMaxWidth().padding(
                    horizontal = HowlSpacing.Medium, vertical = HowlSpacing.ExtraSmall,
                ),
            ) {
                val showSkip = playback.canSkipForward && maxWidth >= 290.dp &&
                    LocalDensity.current.fontScale < 1.4f
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Small),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Row(
                        modifier = Modifier.weight(1f).heightIn(min = HowlSpacing.TouchTarget)
                            .clickable(role = Role.Button, onClickLabel = "Open Now Playing", onClick = onExpand),
                        horizontalArrangement = Arrangement.spacedBy(HowlSpacing.Medium),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        AlbumArt(playback.artworkTrackUri, 40.dp,
                            Modifier.clip(MaterialTheme.shapes.small))
                        Column(Modifier.weight(1f)) {
                            Text(
                                playback.title ?: "Nothing playing",
                                style = MaterialTheme.typography.titleMedium,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            Text(
                                subtitle,
                                style = MaterialTheme.typography.bodySmall,
                                color = colors.onSurfaceVariant,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        }
                    }
                    if (showSkip) {
                        HowlIconButton(
                            label = if (playback.hasNextTrack) "Next track" else "Skip forward 15 seconds",
                            onClick = onSkipForward,
                            enabled = playback.canSkipForward,
                        ) {
                            if (playback.hasNextTrack) SkipForwardGlyph() else SeekForwardGlyph()
                        }
                    }
                    HowlIconButton(
                        label = if (playback.playRequested) "Pause" else "Play",
                        onClick = onToggle,
                        enabled = playback.canToggle,
                        primary = true,
                    ) {
                        PlayPauseGlyph(playback.playRequested)
                    }
                }
            }
        }
    }
}

@Composable
private fun MiniProgress(playback: PlaybackUiState, readPositionMs: () -> Long) {
    val owner = LocalLifecycleOwner.current
    val readPosition by rememberUpdatedState(readPositionMs)
    val position by produceState(playback.positionMs, playback.mediaId, playback.isPlaying, owner) {
        value = playback.positionMs
        if (playback.isPlaying) {
            owner.lifecycle.repeatOnLifecycle(Lifecycle.State.STARTED) {
                while (true) {
                    value = readPosition()
                    delay(500)
                }
            }
        }
    }
    val duration = playback.durationMs
    if (duration <= 0) return
    val fraction = (position.toFloat() / duration).coerceIn(0f, 1f)
    val colors = MaterialTheme.colorScheme
    Box(
        Modifier.fillMaxWidth().height(3.dp).clip(MaterialTheme.shapes.extraSmall)
            .background(colors.outlineVariant.copy(alpha = 0.55f)),
    ) {
        Box(
            Modifier.fillMaxWidth(fraction).fillMaxHeight()
                .background(if (playback.canSeek || playback.isPlaying) colors.primary else colors.outline),
        )
    }
}
