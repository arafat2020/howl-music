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
    displayLarge = barlow(52, 56, FontWeight.SemiBold, -0.8f),
    displayMedium = barlow(39, 44, FontWeight.SemiBold, -0.55f),
    displaySmall = barlow(34, 39, FontWeight.SemiBold, -0.4f),
    headlineLarge = barlow(31, 36, FontWeight.SemiBold, -0.35f),
    headlineMedium = barlow(27, 33, FontWeight.SemiBold, -0.25f),
    headlineSmall = barlow(23, 29, FontWeight.SemiBold, -0.15f),
    titleLarge = barlow(22, 27, FontWeight.SemiBold, 0f),
    titleMedium = barlow(17, 23, FontWeight.SemiBold, 0f),
    titleSmall = barlow(15, 20, FontWeight.SemiBold, 0.1f),
    bodyLarge = barlow(17, 25),
    bodyMedium = barlow(15, 22),
    bodySmall = barlow(13, 19),
    labelLarge = barlow(14, 19, FontWeight.SemiBold, 0.2f),
    labelMedium = barlow(13, 17, FontWeight.Medium, 0.22f),
    labelSmall = barlow(12, 16, FontWeight.Medium, 0.22f),
)
