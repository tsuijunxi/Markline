package com.tsuijunxi.markline.native_.graphic

import android.text.TextPaint
import androidx.annotation.Keep


/**
 * @Author: tsuijunxi
 * @Date:   2023/04/06
 */

@Keep
class TextLayout {

    companion object {
        private val paints = object : ThreadLocal<TextPaint>() {
            override fun initialValue() = TextPaint()
        }

        @JvmStatic
        fun getBounds(txt: String, font: Font): Rect {
            val paint = requireNotNull(paints.get())
            paint.typeface = font.getTypeface()
            paint.textSize = font.getSize()
            paint.textSkewX = if (font.isItalic) -0.25F else 0.0F
            val metrics = paint.fontMetricsInt
            return Rect(0F, metrics.ascent.toFloat(), paint.measureText(txt), (metrics.descent - metrics.ascent).toFloat())
        }
    }
}
