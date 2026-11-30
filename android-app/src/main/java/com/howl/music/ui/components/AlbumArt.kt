package com.howl.music.ui.components

import android.graphics.Bitmap
import android.graphics.drawable.BitmapDrawable
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.size
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.Dp
import coil.compose.AsyncImage
import coil.request.ImageRequest
import com.howl.music.data.artwork.ArtworkRepository

@Composable
fun AlbumArt(
    trackUri: String?,
    size: Dp,
    modifier: Modifier = Modifier,
    contentDescription: String? = null,
    onArtworkColor: ((Color?) -> Unit)? = null,
    placeholder: @Composable (() -> Unit)? = null,
) {
    val context = LocalContext.current.applicationContext
    val pixels = with(LocalDensity.current) { size.roundToPx() }
    val loader = remember(context) { ArtworkRepository.imageLoader(context) }
    key(trackUri, pixels) {
        val request by produceState<ImageRequest?>(null, context) {
            value = ArtworkRepository.request(context, trackUri, pixels)
        }
        Box(
            modifier = modifier.size(size).background(MaterialTheme.colorScheme.surfaceVariant),
            contentAlignment = Alignment.Center,
        ) {
            if (placeholder != null) placeholder()
            else Text("♪", color = MaterialTheme.colorScheme.onSurfaceVariant)
            if (request != null) {
                AsyncImage(
                    model = request,
                    imageLoader = loader,
                    contentDescription = contentDescription,
                    contentScale = ContentScale.Crop,
                    modifier = Modifier.matchParentSize(),
                    onSuccess = { state ->
                        onArtworkColor?.invoke((state.result.drawable as? BitmapDrawable)?.bitmap?.accent())
                    },
                )
            }
        }
    }
}


/** Sample the decoded cover already used on screen. Transparent and nearly grey pixels stay neutral. */
private fun Bitmap.accent(): Color? {
    if (isRecycled || config == Bitmap.Config.HARDWARE) return null
    val weights = FloatArray(12)
    val hsv = FloatArray(3)
    for (row in 0 until 8) {
        for (column in 0 until 8) {
            val pixel = getPixel(width * (2 * column + 1) / 16, height * (2 * row + 1) / 16)
            if (android.graphics.Color.alpha(pixel) < 128) continue
            android.graphics.Color.colorToHSV(pixel, hsv)
            if (hsv[1] < 0.18f || hsv[2] < 0.10f) continue
            val bucket = ((hsv[0] + 15f) / 30f).toInt() % weights.size
            weights[bucket] += hsv[1] * hsv[2]
        }
    }
    val strongest = weights.indices.maxBy { weights[it] }
    if (weights[strongest] == 0f) return null
    return Color.hsv(strongest * 30f, saturation = 0.52f, value = 0.67f)
}
