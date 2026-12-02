package com.howl.music.ui.theme

import androidx.compose.material3.Typography
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp
import com.howl.music.R

private val Barlow = FontFamily(
    Font(R.font.barlow_regular, FontWeight.Normal),
    Font(R.font.barlow_medium, FontWeight.Medium),
    Font(R.font.barlow_semibold, FontWeight.SemiBold),
    Font(R.font.barlow_bold, FontWeight.Bold),
)

private fun barlow(
    size: Int,
    line: Int,
    weight: FontWeight = FontWeight.Normal,
    tracking: Float = 0.15f,
) = TextStyle(
    fontFamily = Barlow,
    fontWeight = weight,
    fontSize = size.sp,
    lineHeight = line.sp,
    letterSpacing = tracking.sp,
)

internal val HowlTypography = Typography(
    displayLarge = barlow(44, 48, FontWeight.Bold, -1.05f),
    displayMedium = barlow(32, 36, FontWeight.Bold, -0.7f),
    displaySmall = barlow(28, 32, FontWeight.Bold, -0.45f),
    headlineLarge = barlow(24, 28, FontWeight.Bold, -0.35f),
    headlineMedium = barlow(21, 25, FontWeight.SemiBold, -0.25f),
    headlineSmall = barlow(19, 23, FontWeight.SemiBold, -0.15f),
    titleLarge = barlow(17, 21, FontWeight.SemiBold, -0.05f),
    titleMedium = barlow(15, 19, FontWeight.SemiBold, 0f),
    titleSmall = barlow(13, 17, FontWeight.SemiBold, 0.04f),
    bodyLarge = barlow(15, 20, tracking = 0.02f),
    bodyMedium = barlow(13, 17, tracking = 0.02f),
    bodySmall = barlow(12, 16, tracking = 0.02f),
    labelLarge = barlow(13, 16, FontWeight.SemiBold, 0.28f),
    labelMedium = barlow(12, 15, FontWeight.Medium, 0.22f),
    labelSmall = barlow(11, 14, FontWeight.Medium, 0.24f),
)
