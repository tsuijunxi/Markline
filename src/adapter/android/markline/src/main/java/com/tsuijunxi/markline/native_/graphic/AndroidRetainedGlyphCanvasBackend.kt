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
    fun draw(
        canvas: Canvas?,
        paint: Paint,
        glyphIds: IntArray,
        positions: FloatArray,
        stableFontId: String,
        fontGeneration: Long,
        resolver: FontResolver?
    ): Int {
        if (Build.VERSION.SDK_INT < 31) return API_UNAVAILABLE
        if (canvas == null) return CANVAS_UNAVAILABLE
        if (glyphIds.isEmpty() || positions.size != glyphIds.size * 2) return INVOCATION_FAILED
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
            paint.style = Style.FILL
            try {
                method.invoke(canvas, glyphIds, 0, positions, 0, glyphIds.size, font, paint)
                DRAWN
            } finally {
                paint.style = previousStyle
            }
        } catch (_: ReflectiveOperationException) {
            INVOCATION_FAILED
        } catch (_: RuntimeException) {
            INVOCATION_FAILED
        }
    }
}
