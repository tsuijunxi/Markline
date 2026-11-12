//
//  AndroidRetainedGlyphCanvasBackend.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Paint.Style
import android.os.Build
import androidx.annotation.Keep

@Keep
object AndroidRetainedGlyphCanvasBackend {
    const val DRAWN = 0
    const val API_UNAVAILABLE = 1
    const val FONT_UNAVAILABLE = 2
    const val CANVAS_UNAVAILABLE = 3
    const val INVOCATION_FAILED = 4

    interface FontResolver {
        fun resolve(stableFontId: String, fontGeneration: Long): Any?
    }

    @JvmStatic
    @JvmOverloads
    fun draw(
        canvas: Canvas?,
        paint: Paint,
        glyphIds: IntArray,
        positions: FloatArray,
        stableFontId: String,
        fontGeneration: Long,
        resolver: FontResolver?,
        fontSize: Float,
        boldStrokeWidth: Float = 0f
    ): Int {
        if (Build.VERSION.SDK_INT < 31) return API_UNAVAILABLE
        if (canvas == null) return CANVAS_UNAVAILABLE
        if (glyphIds.isEmpty() || positions.size != glyphIds.size * 2 || !fontSize.isFinite() || fontSize <= 0f) return INVOCATION_FAILED
        if (!boldStrokeWidth.isFinite() || boldStrokeWidth < 0f) return INVOCATION_FAILED
        val font = resolver?.resolve(stableFontId, fontGeneration) ?: return FONT_UNAVAILABLE
        return try {
            val fontClass = Class.forName("android.graphics.fonts.Font")
            if (!fontClass.isInstance(font)) return FONT_UNAVAILABLE
            val method = Canvas::class.java.getMethod(
                "drawGlyphs",
                IntArray::class.java, Integer.TYPE,
                FloatArray::class.java, Integer.TYPE,
                Integer.TYPE, fontClass, Paint::class.java
            )
            val previousStyle = paint.style
            val previousSize = paint.textSize
            val previousSkew = paint.textSkewX
            val previousStrokeWidth = paint.strokeWidth
            val previousStrokeJoin = paint.strokeJoin
            val previousFakeBold = paint.isFakeBoldText
            paint.style = if (boldStrokeWidth > 0f) Style.FILL_AND_STROKE else Style.FILL
            paint.strokeWidth = boldStrokeWidth
            paint.strokeJoin = Paint.Join.ROUND
            paint.isFakeBoldText = false
            paint.textSize = fontSize
            paint.textSkewX = 0f
            try {
                method.invoke(canvas, glyphIds, 0, positions, 0, glyphIds.size, font, paint)
                DRAWN
            } finally {
                paint.style = previousStyle
                paint.textSize = previousSize
                paint.textSkewX = previousSkew
                paint.strokeWidth = previousStrokeWidth
                paint.strokeJoin = previousStrokeJoin
                paint.isFakeBoldText = previousFakeBold
            }
        } catch (_: ReflectiveOperationException) {
            INVOCATION_FAILED
        } catch (_: RuntimeException) {
            INVOCATION_FAILED
        }
    }
}
