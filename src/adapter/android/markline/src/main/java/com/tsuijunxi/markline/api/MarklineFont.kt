package com.tsuijunxi.markline.api

import androidx.annotation.Keep

@Keep
data class MarklineFontFace(
    val family: String,
    val assetPath: String,
    val faceIndex: Int = 0,
    val weight: Int = 400,
    val italic: Boolean = false,
    val defaultSans: Boolean = false,
    val emoji: Boolean = false,
    val scripts: List<String> = emptyList(),
    val locales: List<String> = emptyList()
)
