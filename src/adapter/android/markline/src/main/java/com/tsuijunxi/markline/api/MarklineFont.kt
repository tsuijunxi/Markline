//
//  MarklineFont.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import androidx.annotation.Keep

/**
 * Asset-backed font face registration, including fallback hints.
 * @property family Family name used in Markline font requests.
 * @property assetPath Font file path relative to application assets.
 * @property faceIndex Face index within a collection file; zero for a single-face font.
 * @property weight CSS-style font weight, normally 100 through 900.
 * @property italic Whether the face is italic.
 * @property defaultSans Whether to consider this face for default sans-serif requests.
 * @property emoji Whether the face is intended for emoji fallback.
 * @property scripts Optional script hints for fallback selection.
 * @property locales Optional locale hints for fallback selection.
 */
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
