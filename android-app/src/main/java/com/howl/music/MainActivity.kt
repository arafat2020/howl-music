package com.howl.music

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.viewModels
import androidx.compose.runtime.mutableStateOf
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.lifecycleScope
import androidx.core.content.ContextCompat
import androidx.media3.common.MediaItem
import androidx.media3.common.MediaMetadata
import androidx.media3.common.Player
import androidx.media3.common.util.UnstableApi
import androidx.media3.session.MediaController
import androidx.media3.session.SessionResult
import com.howl.music.bridge.AnalysisSnapshot
import com.howl.music.data.db.LibraryRow
import com.howl.music.data.db.HowlDatabase
import com.howl.music.data.prefs.PreferencesRepository
import com.howl.music.data.prefs.RepeatDefault
import com.howl.music.media.HowlPlaybackService
import com.howl.music.media.PlaybackAnalysis
import com.howl.music.media.PlaybackOutputDiagnostics
import com.howl.music.media.PlaybackQueue
import com.howl.music.ui.queue.QueueTrack
import com.howl.music.ui.queue.QueueUiState
import com.howl.music.ui.components.HowlButton
import com.howl.music.ui.debug.ArtworkPreviewActivity
import com.howl.music.ui.debug.ComponentGalleryActivity
import com.howl.music.ui.debug.ScanActivity
import com.howl.music.ui.eq.EqualizerViewModel
import com.howl.music.ui.theme.HowlTheme
import com.howl.music.ui.launch.HowlLaunchGate
import com.howl.music.ui.nav.HowlNavHost
import com.howl.music.ui.player.PlaybackUiState
import com.howl.music.ui.player.RepeatUiMode
import kotlinx.coroutines.launch
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlin.coroutines.resume

@UnstableApi
class MainActivity : ComponentActivity() {
    private val equalizer by viewModels<EqualizerViewModel>()
    private val database by lazy { HowlDatabase.open(this) }
    private val preferences by lazy { PreferencesRepository(database) }
    private var connection: PlayerController? = null
    private val player = mutableStateOf<MediaController?>(null)
    private val queue = mutableStateOf(QueueUiState())
    private val queueMessage = mutableStateOf<String?>(null)
    private val playback = mutableStateOf(PlaybackUiState())
    private var pendingMediaId: String? = null
    private val pendingDiagnostics = mutableStateOf(false)

    private val listener = object : Player.Listener {
        override fun onEvents(player: Player, events: Player.Events) {
            completePendingAction(player)
            updatePlayer(player)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            val reduceMotion = preferences.reducedMotion.collectAsStateWithLifecycle(initialValue = true).value
            HowlTheme(reduceMotion = reduceMotion) {
                HowlLaunchGate {
                    HowlNavHost(
                        playback = playback.value,
                        readAnalysis = ::readAnalysis,
                        readOutputDiagnostics = ::readOutputDiagnostics,
                        equalizer = equalizer,
                        onToggle = ::togglePlayback,
                        onPlayTrack = ::playTrack,
                        onPlayNext = { queueTrack(it, PlaybackQueue.Action.AddNext) },
                        queue = queue.value,
                        queueMessage = queueMessage.value,
                        onQueueMessageShown = { queueMessage.value = null },
                        onQueueEdit = ::editQueue,
                        onScan = { startActivity(Intent(this, ScanActivity::class.java)) },
                        onSeek = ::seek,
                        onSkipBack = { skip(back = true) },
                        onSkipForward = { skip(back = false) },
                        onCycleRepeat = ::cycleRepeat,
                        onToggleShuffle = ::toggleShuffle,
                        reduceMotionPreference = reduceMotion,
                        onReduceMotionChange = { enabled -> lifecycleScope.launch { preferences.setReducedMotion(enabled) } },
                        readPositionMs = { player.value?.currentPosition ?: 0L },
                        debugTools = if (BuildConfig.DEBUG) {
                            {
                                HowlButton("Scan music", { startActivity(Intent(this@MainActivity, ScanActivity::class.java)) }, primary = false)
                                HowlButton("Artwork preview", { startActivity(Intent(this@MainActivity, ArtworkPreviewActivity::class.java)) }, primary = false)
                                HowlButton("Component gallery", { startActivity(Intent(this@MainActivity, ComponentGalleryActivity::class.java)) }, primary = false)
                                HowlButton(
                                    label = "Engine diagnostics",
                                    onClick = ::openDiagnostics,
                                    enabled = playback.value.canToggle,
                                    primary = false,
                                )
                            }
                        } else null,
                    )
                }
            }
        }
    }

    override fun onStart() {
        super.onStart()
        connection = PlayerController(this, ::attachPlayer, ::onPlaybackUnavailable)
    }

    override fun onStop() {
        player.value?.removeListener(listener)
        player.value = null
        queue.value = queue.value.copy(canEdit = false)
        playback.value = playback.value.copy(
            canToggle = false, canSeek = false, canSkipBack = false, canSkipForward = false, hasPreviousTrack = false, hasNextTrack = false, isPlaying = false,
        )
        pendingMediaId = null
        pendingDiagnostics.value = false
        equalizer.connect(null)
        connection?.close()
        connection = null
        super.onStop()
    }

    override fun onDestroy() {
        super.onDestroy()
        database.close()
    }

    private suspend fun readAnalysis(): AnalysisSnapshot =
        readPlaybackAnalysis(Bundle.EMPTY)?.let(PlaybackAnalysis::snapshot) ?: AnalysisSnapshot.Silent

    private suspend fun readOutputDiagnostics(): PlaybackOutputDiagnostics? {
        val args = Bundle().apply { putBoolean(PlaybackAnalysis.DIAGNOSTICS_ONLY, true) }
        return readPlaybackAnalysis(args)?.let(PlaybackOutputDiagnostics::read)
    }

    private suspend fun readPlaybackAnalysis(args: Bundle): Bundle? {
        val controller = player.value ?: return null
        if (!controller.isSessionCommandAvailable(PlaybackAnalysis.read)) return null
        return suspendCancellableCoroutine { continuation ->
            val future = controller.sendCustomCommand(PlaybackAnalysis.read, args)
            continuation.invokeOnCancellation { future.cancel(false) }
            future.addListener({
                val result = runCatching { future.get() }.getOrNull()
                continuation.resume(
                    result?.extras?.takeIf {
                        player.value === controller && result.resultCode == SessionResult.RESULT_SUCCESS
                    },
                )
            }, ContextCompat.getMainExecutor(this))
        }
    }

    private fun seek(mediaId: String, positionMs: Long) {
        val controller = player.value ?: return
        if (pendingMediaId == null && controller.currentMediaItem?.mediaId == mediaId &&
            controller.isCommandAvailable(Player.COMMAND_SEEK_IN_CURRENT_MEDIA_ITEM)
        ) {
            controller.seekTo(positionMs)
        }
    }

    private fun attachPlayer(controller: MediaController) {
        player.value = controller
        equalizer.connect(controller)
        controller.addListener(listener)
        lifecycleScope.launch { applyPlaybackPreferences(controller) }
        updatePlayer(controller)
    }

    private suspend fun applyPlaybackPreferences(controller: MediaController) {
        val prefs = preferences.get()
        if (controller.isCommandAvailable(Player.COMMAND_SET_REPEAT_MODE) &&
            controller.currentMediaItem?.mediaId != HowlPlaybackService.SAMPLE_MEDIA_ID
        ) {
            controller.repeatMode = prefs.repeat.toPlayerRepeat()
        }
        if (controller.isCommandAvailable(Player.COMMAND_SET_SHUFFLE_MODE)) {
            controller.shuffleModeEnabled = prefs.shuffle
        }
        if (player.value === controller) updatePlayer(controller)
    }

    private fun cycleRepeat() {
        val controller = player.value ?: return
        if (!controller.isCommandAvailable(Player.COMMAND_SET_REPEAT_MODE)) return
        if (controller.currentMediaItem?.mediaId == HowlPlaybackService.SAMPLE_MEDIA_ID) return
        val next = when (controller.repeatMode) {
            Player.REPEAT_MODE_OFF -> Player.REPEAT_MODE_ALL
            Player.REPEAT_MODE_ALL -> Player.REPEAT_MODE_ONE
            else -> Player.REPEAT_MODE_OFF
        }
        controller.repeatMode = next
        lifecycleScope.launch { preferences.setRepeat(next.toRepeatDefault()) }
        updatePlayer(controller)
    }

    private fun toggleShuffle() {
        val controller = player.value ?: return
        if (!controller.isCommandAvailable(Player.COMMAND_SET_SHUFFLE_MODE)) return
        val enabled = !controller.shuffleModeEnabled
        controller.shuffleModeEnabled = enabled
        lifecycleScope.launch { preferences.setShuffle(enabled) }
        updatePlayer(controller)
    }

    private fun onPlaybackUnavailable(message: String) {
        equalizer.connect(null)
        player.value = null
        queue.value = queue.value.copy(canEdit = false)
        pendingMediaId = null
        pendingDiagnostics.value = false
        playback.value = PlaybackUiState(status = message)
    }

    private fun togglePlayback() {
        val controller = player.value ?: return
        if (controller.playWhenReady && controller.playbackState != Player.STATE_ENDED &&
            controller.playbackState != Player.STATE_IDLE
        ) {
            controller.pause()
        } else if (controller.currentMediaItem == null) {
            if (BuildConfig.DEBUG) {
                selectMedia(controller, MediaItem.Builder().setMediaId(HowlPlaybackService.SAMPLE_MEDIA_ID).build())
            }
        } else {
            startPlayback(controller)
        }
    }

    private fun playTrack(track: LibraryRow) = queueTrack(track, PlaybackQueue.Action.AddNow)

    private fun queueTrack(track: LibraryRow, action: PlaybackQueue.Action) {
        val uri = track.uri ?: return
        val item = MediaItem.Builder()
            .setRequestMetadata(MediaItem.RequestMetadata.Builder().setMediaUri(Uri.parse(uri)).build())
            .setMediaMetadata(MediaMetadata.Builder().setTitle(track.title).setArtist(track.artist).build())
            .build()
        sendQueueEdit(action, Bundle().apply { putBundle(PlaybackQueue.MEDIA, item.toBundle()) })
    }

    private fun editQueue(action: PlaybackQueue.Action, id: String, target: String) {
        sendQueueEdit(action, Bundle().apply {
            putString(PlaybackQueue.ENTRY_ID, id)
            putString(PlaybackQueue.TARGET_ID, target)
        })
    }

    private fun sendQueueEdit(action: PlaybackQueue.Action, args: Bundle) {
        val controller = player.value
        if (controller == null || !controller.isSessionCommandAvailable(PlaybackQueue.edit)) {
            queueMessage.value = "Playback is unavailable."
            return
        }
        args.putString(PlaybackQueue.ACTION, action.name)
        val future = controller.sendCustomCommand(PlaybackQueue.edit, args)
        future.addListener({
            if (player.value === controller) {
                val result = runCatching { future.get() }.getOrNull()
                if (result?.resultCode != SessionResult.RESULT_SUCCESS) {
                    queueMessage.value = result?.extras?.getString(PlaybackQueue.ERROR_MESSAGE)
                        ?: when (result?.resultCode) {
                            SessionResult.RESULT_ERROR_IO ->
                                "Couldn’t copy track for playback (permission or storage)."
                            else -> "Couldn’t update the queue."
                        }
                }
            }
        }, ContextCompat.getMainExecutor(this))
    }

    private fun skip(back: Boolean) {
        val controller = player.value ?: return
        if (back) {
            if (controller.hasPreviousMediaItem() &&
                controller.isCommandAvailable(Player.COMMAND_SEEK_TO_PREVIOUS_MEDIA_ITEM)
            ) controller.seekToPreviousMediaItem()
            else if (controller.isCommandAvailable(Player.COMMAND_SEEK_BACK)) controller.seekBack()
        } else {
            if (controller.hasNextMediaItem() &&
                controller.isCommandAvailable(Player.COMMAND_SEEK_TO_NEXT_MEDIA_ITEM)
            ) controller.seekToNextMediaItem()
            else if (controller.isCommandAvailable(Player.COMMAND_SEEK_FORWARD)) controller.seekForward()
        }
    }

    private fun selectMedia(controller: MediaController, item: MediaItem) {
        if (!controller.isCommandAvailable(Player.COMMAND_SET_MEDIA_ITEM)) return
        pendingMediaId = item.mediaId
        updatePlayer(controller)
        controller.setMediaItem(item)
    }

    private fun startPlayback(player: Player) {
        if (player.currentMediaItem?.mediaId == HowlPlaybackService.SAMPLE_MEDIA_ID) {
            player.repeatMode = Player.REPEAT_MODE_ONE
        }
        if (player.playbackState == Player.STATE_IDLE) player.prepare()
        player.play()
    }

    private fun openDiagnostics() {
        val controller = player.value ?: return
        pendingDiagnostics.value = true
        updatePlayer(controller)
        if (controller.currentMediaItem == null) {
            completePendingAction(controller)
        } else {
            controller.setMediaItem(MediaItem.EMPTY)
        }
    }

    private fun completePendingAction(player: Player) {
        if (pendingMediaId != null && player.isCommandAvailable(Player.COMMAND_PREPARE) &&
            player.currentMediaItem?.mediaId == pendingMediaId
        ) {
            pendingMediaId = null
            startPlayback(player)
        }
        if (pendingDiagnostics.value && player.currentMediaItem == null) {
            pendingDiagnostics.value = false
            startActivity(Intent(this, EngineDebugActivity::class.java))
        }
    }

    private fun updatePlayer(player: Player) {
        val item = player.currentMediaItem
        val readyForCommands = pendingMediaId == null && !pendingDiagnostics.value
        val currentIndex = player.currentMediaItemIndex
        fun queueTrackAt(index: Int): QueueTrack {
            val track = player.getMediaItemAt(index)
            return QueueTrack(
                track.mediaId, track.mediaMetadata.title?.toString() ?: track.mediaId,
                track.mediaMetadata.artist?.toString(), track.requestMetadata.mediaUri?.toString(),
            )
        }
        val hasTimeline = player.isCommandAvailable(Player.COMMAND_GET_TIMELINE)
        if (hasTimeline) {
            queue.value = QueueUiState(
                current = if (currentIndex in 0 until player.mediaItemCount) queueTrackAt(currentIndex) else null,
                upcoming = (currentIndex + 1 until player.mediaItemCount).map(::queueTrackAt),
                canEdit = (player as? MediaController)?.isSessionCommandAvailable(PlaybackQueue.edit) == true,
            )
        }
        val previous = hasTimeline && player.hasPreviousMediaItem() &&
            player.isCommandAvailable(Player.COMMAND_SEEK_TO_PREVIOUS_MEDIA_ITEM)
        val next = hasTimeline && player.hasNextMediaItem() &&
            player.isCommandAvailable(Player.COMMAND_SEEK_TO_NEXT_MEDIA_ITEM)
        val upcomingCount = if (hasTimeline) {
            (player.mediaItemCount - currentIndex - 1).coerceAtLeast(0)
        } else {
            queue.value.upcoming.size
        }
        playback.value = PlaybackUiState(
            hasPreviousTrack = previous,
            hasNextTrack = next,
            mediaId = item?.mediaId,
            artist = player.mediaMetadata.artist?.toString(),
            durationMs = player.duration.coerceAtLeast(0L),
            canSkipBack = readyForCommands && (previous || player.isCommandAvailable(Player.COMMAND_SEEK_BACK)),
            canSkipForward = readyForCommands && (next || player.isCommandAvailable(Player.COMMAND_SEEK_FORWARD)),
            title = item?.let { player.mediaMetadata.title?.toString() ?: it.mediaId },
            artworkTrackUri = (item?.requestMetadata?.mediaUri ?: item?.localConfiguration?.uri)?.toString(),
            status = player.playerError?.message ?: when {
                pendingMediaId != null -> "Loading track"
                player.playbackState == Player.STATE_READY -> if (player.isPlaying) "Playing" else "Paused"
                player.playbackState == Player.STATE_ENDED -> "Ended"
                else -> "Idle"
            },
            playRequested = player.playWhenReady && player.playbackState != Player.STATE_IDLE &&
                player.playbackState != Player.STATE_ENDED,
            canToggle = readyForCommands && if (item == null) {
                BuildConfig.DEBUG && player.isCommandAvailable(Player.COMMAND_SET_MEDIA_ITEM)
            } else {
                player.isCommandAvailable(Player.COMMAND_PLAY_PAUSE)
            },
            canSeek = readyForCommands && player.isCommandAvailable(Player.COMMAND_SEEK_IN_CURRENT_MEDIA_ITEM),
            isPlaying = player.isPlaying,
            positionMs = player.currentPosition,
            repeatMode = player.repeatMode.toRepeatUi(),
            shuffleEnabled = player.shuffleModeEnabled,
            canSetRepeat = readyForCommands &&
                player.isCommandAvailable(Player.COMMAND_SET_REPEAT_MODE) &&
                item?.mediaId != HowlPlaybackService.SAMPLE_MEDIA_ID,
            canSetShuffle = readyForCommands && player.isCommandAvailable(Player.COMMAND_SET_SHUFFLE_MODE),
            upcomingCount = upcomingCount,
        )
    }
}

private fun RepeatDefault.toPlayerRepeat(): Int = when (this) {
    RepeatDefault.Off -> Player.REPEAT_MODE_OFF
    RepeatDefault.One -> Player.REPEAT_MODE_ONE
    RepeatDefault.All -> Player.REPEAT_MODE_ALL
}

private fun Int.toRepeatDefault(): RepeatDefault = when (this) {
    Player.REPEAT_MODE_ONE -> RepeatDefault.One
    Player.REPEAT_MODE_ALL -> RepeatDefault.All
    else -> RepeatDefault.Off
}

private fun Int.toRepeatUi(): RepeatUiMode = when (this) {
    Player.REPEAT_MODE_ONE -> RepeatUiMode.One
    Player.REPEAT_MODE_ALL -> RepeatUiMode.All
    else -> RepeatUiMode.Off
}
