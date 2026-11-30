package com.howl.music.ui.launch

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.howl.music.R
import com.howl.music.ui.theme.HowlPalette
import com.howl.music.ui.theme.HowlSpacing
import com.howl.music.ui.theme.LocalMotionMode
import com.howl.music.ui.theme.MotionMode
import kotlinx.coroutines.delay

/**
 * First-frame brand surface after the system splash: wolf + HOWL on a lime/purple/orange
 * atmosphere that matches [HowlPalette].
 */
@Composable
internal fun HowlLaunchGate(content: @Composable () -> Unit) {
    val motion = LocalMotionMode.current
    var showBrand by rememberSaveable { mutableStateOf(true) }
    LaunchedEffect(Unit) {
        if (showBrand) {
            delay(if (motion == MotionMode.Full) 550L else 300L)
            showBrand = false
        }
    }
    if (showBrand) {
        HowlLaunchScreen(Modifier.fillMaxSize())
    } else {
        content()
    }
}

@Composable
internal fun HowlLaunchScreen(modifier: Modifier = Modifier) {
    BoxWithConstraints(modifier.background(HowlPalette.Canvas)) {
        val wolfSize = minOf(maxWidth * 0.75f, maxHeight * 0.55f, 240.dp)
        val gap = minOf(maxHeight * 0.035f, HowlSpacing.Large)
        Image(
            painter = painterResource(R.drawable.howl_launch_atmosphere),
            contentDescription = null,
            modifier = Modifier.fillMaxSize().alpha(0.85f),
            contentScale = ContentScale.Crop,
        )
        Column(
            Modifier
                .align(Alignment.Center)
                .padding(HowlSpacing.Screen),
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            Image(
                painter = painterResource(R.drawable.howl_wolf_splash),
                contentDescription = null,
                modifier = Modifier.size(wolfSize),
                contentScale = ContentScale.Fit,
            )
            Spacer(Modifier.height(gap))
            Text(
                "HOWL",
                color = HowlPalette.Lime,
                style = MaterialTheme.typography.displayMedium.copy(
                    fontWeight = FontWeight.Bold,
                    fontSize = minOf(44f, wolfSize.value * 0.2f).sp,
                    letterSpacing = 6.sp,
                ),
                maxLines = 1,
            )
        }
    }
}
