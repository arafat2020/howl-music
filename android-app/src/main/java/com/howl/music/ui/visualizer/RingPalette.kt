package com.howl.music.ui.visualizer

import android.graphics.Bitmap
import androidx.compose.ui.graphics.Color
import androidx.palette.graphics.Palette
import com.howl.music.ui.theme.HowlPalette

/** Three inks for the glass ring. Theme colors are the fallback when artwork yields nothing usable. */
internal data class RingPalette(
    val glow: Color,
    val mid: Color,
    val edge: Color,
)

internal val ThemeRings = RingPalette(
    glow = HowlPalette.Lime,
    mid = HowlPalette.Purple,
    edge = HowlPalette.Orange,
)

/**
 * Vibrant, then dominant, swatches from [androidx.palette]. Grey and near-black covers
 * return null so the caller can keep [ThemeRings].
 */
internal fun Bitmap.ringPalette(): RingPalette? {
    if (isRecycled) return null
    val source = if (config == Bitmap.Config.HARDWARE) copy(Bitmap.Config.ARGB_8888, false) ?: return null else this
    val generated = runCatching {
        Palette.from(source).clearFilters().maximumColorCount(16).generate()
    }.getOrNull() ?: return null
    val glow = generated.vibrantSwatch.ink()
        ?: generated.lightVibrantSwatch.ink()
        ?: generated.dominantSwatch.ink()
        ?: return null
    val mid = generated.darkVibrantSwatch.ink()
        ?: generated.mutedSwatch.ink()
        ?: generated.dominantSwatch.ink()
        ?: glow
    val edge = generated.lightVibrantSwatch.ink()
        ?: generated.vibrantSwatch.ink()
        ?: generated.lightMutedSwatch.ink()
        ?: glow
    return RingPalette(glow, mid, edge)
}

private fun Palette.Swatch?.ink(): Color? {
    val swatch = this ?: return null
    val hsv = FloatArray(3)
    android.graphics.Color.colorToHSV(swatch.rgb, hsv)
    if (hsv[1] < 0.18f || hsv[2] < 0.15f) return null
    hsv[1] = hsv[1].coerceIn(0.42f, 0.88f)
    hsv[2] = hsv[2].coerceIn(0.48f, 0.82f)
    return Color.hsv(hsv[0], hsv[1], hsv[2])
}
