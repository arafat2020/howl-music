package com.howl.music

import android.app.PendingIntent
import android.appwidget.AppWidgetManager
import android.appwidget.AppWidgetProvider
import android.content.Context
import android.content.Intent
import android.media.AudioManager
import android.os.Handler
import android.os.Looper
import android.widget.RemoteViews
import androidx.media3.common.Player
import androidx.media3.common.util.UnstableApi

@UnstableApi
class PlayerWidget : AppWidgetProvider() {
    override fun onUpdate(context: Context, manager: AppWidgetManager, ids: IntArray) {
        val views = RemoteViews(context.packageName, R.layout.player_widget)
        views.setOnClickPendingIntent(
            R.id.widget_open,
            PendingIntent.getActivity(
                context, 0, Intent(context, MainActivity::class.java),
                PendingIntent.FLAG_IMMUTABLE,
            ),
        )
        for ((view, action) in actions) {
            val intent = Intent(context, PlayerWidget::class.java)
                .setAction("${context.packageName}.widget.$action")
            views.setOnClickPendingIntent(
                view, PendingIntent.getBroadcast(context, 0, intent, PendingIntent.FLAG_IMMUTABLE),
            )
        }
        manager.updateAppWidget(ids, views)
    }

    override fun onReceive(context: Context, intent: Intent) {
        val prefix = "${context.packageName}.widget."
        when (intent.action) {
            prefix + VOLUME_DOWN -> adjustVolume(context, AudioManager.ADJUST_LOWER)
            prefix + VOLUME_UP -> adjustVolume(context, AudioManager.ADJUST_RAISE)
            prefix + PREVIOUS -> controlPlayback(context, Player.COMMAND_SEEK_TO_PREVIOUS_MEDIA_ITEM)
            prefix + TOGGLE -> controlPlayback(context, Player.COMMAND_PLAY_PAUSE)
            prefix + NEXT -> controlPlayback(context, Player.COMMAND_SEEK_TO_NEXT_MEDIA_ITEM)
            else -> super.onReceive(context, intent)
        }
    }

    private fun adjustVolume(context: Context, direction: Int) {
        context.getSystemService(AudioManager::class.java)
            ?.adjustStreamVolume(AudioManager.STREAM_MUSIC, direction, AudioManager.FLAG_SHOW_UI)
    }

    private fun controlPlayback(context: Context, command: Int) {
        val pending = goAsync()
        val handler = Handler(Looper.getMainLooper())
        var connection: PlayerController? = null
        val finish = Runnable {
            connection?.close()
            pending.finish()
        }
        fun complete() {
            handler.removeCallbacks(finish)
            finish.run()
        }
        handler.postDelayed(finish, 4_000)
        try {
            connection = PlayerController(
                context.applicationContext,
                onConnected = { player ->
                    try {
                        if (player.isCommandAvailable(command)) {
                            when (command) {
                                Player.COMMAND_SEEK_TO_PREVIOUS_MEDIA_ITEM -> player.seekToPreviousMediaItem()
                                Player.COMMAND_SEEK_TO_NEXT_MEDIA_ITEM -> player.seekToNextMediaItem()
                                Player.COMMAND_PLAY_PAUSE -> {
                                    if (player.playWhenReady && player.playbackState != Player.STATE_ENDED) {
                                        player.pause()
                                    } else {
                                        player.play()
                                    }
                                }
                            }
                        }
                    } finally {
                        complete()
                    }
                },
                onUnavailable = { complete() },
            )
        } catch (failure: RuntimeException) {
            android.util.Log.w("PlayerWidget", "Unable to connect to playback", failure)
            complete()
        }
    }

    private companion object {
        const val PREVIOUS = "previous"
        const val TOGGLE = "toggle"
        const val NEXT = "next"
        const val VOLUME_DOWN = "volume_down"
        const val VOLUME_UP = "volume_up"
        val actions = mapOf(
            R.id.widget_previous to PREVIOUS,
            R.id.widget_toggle to TOGGLE,
            R.id.widget_next to NEXT,
            R.id.widget_volume_down to VOLUME_DOWN,
            R.id.widget_volume_up to VOLUME_UP,
        )
    }
}
