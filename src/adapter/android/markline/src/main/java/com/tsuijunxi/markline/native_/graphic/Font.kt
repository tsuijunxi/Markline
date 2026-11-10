//
//  Font.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import android.graphics.Typeface
import androidx.annotation.Keep

@Keep
class Font(private val typeface: Typeface, private val size: Float, val isItalic: Boolean) {

    fun getTypeface(): Typeface {
        return typeface
    }

    fun getSize(): Float {
        return size
    }

    companion object {
        private const val TEX_FONT_STYLE_PLAIN = 1
        private const val TEX_FONT_STYLE_BOLD = 2
        private const val TEX_FONT_STYLE_ITALIC = 4

        @JvmStatic
        fun create(name: String?, style: Int, size: Float): Font {
            val typeface = Typeface.create(name, typefaceStyle(style))
            return Font(typeface, size, needsSyntheticItalic(style, typeface))
        }

        private fun typefaceStyle(style: Int): Int {
            val bold = style and TEX_FONT_STYLE_BOLD != 0
            val italic = style and TEX_FONT_STYLE_ITALIC != 0
            return when {
                bold && italic -> Typeface.BOLD_ITALIC
                bold -> Typeface.BOLD
                italic -> Typeface.ITALIC
                else -> Typeface.NORMAL
            }
        }

        private fun needsSyntheticItalic(style: Int, typeface: Typeface): Boolean =
            style and TEX_FONT_STYLE_ITALIC != 0 && typeface.style and Typeface.ITALIC == 0
    }
}
