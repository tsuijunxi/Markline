//
//  AndroidTextAppearanceTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Rect
import android.os.Build
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineInitializer
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class AndroidTextAppearanceTest {
    private data class PaintedText(val bounds: Rect, val pixels: List<Int>)

    private fun render(source: String, size: Float): PaintedText {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext.applicationContext as Application
        MarklineInitializer.init(context)
        val param = MarklineParam(source, MLSize(500f, TypedValue.COMPLEX_UNIT_DIP), MLSize(size, TypedValue.COMPLEX_UNIT_DIP), fontName = "sans")
        return requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
            val bitmap = Bitmap.createBitmap((500 * screenDensity).toInt(), (100 * screenDensity).toInt(), Bitmap.Config.ARGB_8888)
            val canvas = Canvas(bitmap).apply { scale(screenDensity, screenDensity) }
            val graphics = Graphics2D(context, canvas)
            try {
                instrumentation.runOnMainSync { assertTrue(document.paintDocument(graphics, 0, 0)) }
                val bounds = Rect()
                val pixels = IntArray(bitmap.width * bitmap.height)
                bitmap.getPixels(pixels, 0, bitmap.width, 0, 0, bitmap.width, bitmap.height)
                for (y in 0 until bitmap.height) for (x in 0 until bitmap.width) {
                    if (pixels[y * bitmap.width + x] ushr 24 != 0) bounds.union(x, y, x + 1, y + 1)
                }
                assertTrue("Text must produce visible glyphs", !bounds.isEmpty)
                PaintedText(bounds, pixels.toList())
            } finally {
                graphics.releaseCommittedTextBitmap()
                bitmap.recycle()
            }
        }
    }

    @Test fun retainedGlyphInkUsesTheShapedFontSize() {
        assumeTrue(Build.VERSION.SDK_INT >= 31)
        val small = render("MMMMMM", 12f).bounds
        val large = render("MMMMMM", 32f).bounds
        assertTrue("Glyph height must grow with the requested size: $small -> $large", large.height() > small.height() * 2)
        assertEquals("Ink width and shaped positions must scale together", 32.0 / 12, large.width().toDouble() / small.width(), 0.25)
    }

    @Test fun systemFontFallbackPreservesAllFourEmphasisStyles() {
        assumeTrue(Build.VERSION.SDK_INT >= 31)
        val rendered = listOf("MMMMMM", "**MMMMMM**", "*MMMMMM*", "***MMMMMM***").map { render(it, 24f).pixels }
        assertEquals("Normal, bold, italic and bold italic must draw different glyphs", 4, rendered.distinct().size)
    }

    @Test fun headingGlyphsAreLargerThanBodyGlyphs() {
        assumeTrue(Build.VERSION.SDK_INT >= 31)
        val body = render("MMMMMM", 16f).bounds
        val heading = render("# MMMMMM", 16f).bounds
        val expected = render("**MMMMMM**", 24f).bounds
        assertTrue("Heading glyphs must be larger than body glyphs", heading.height() > body.height())
        assertEquals("H1 must draw at the configured 1.5x font size", expected.width(), heading.width())
        assertEquals(expected.height(), heading.height())
    }

    @Test fun codeBlocksUseEqualAdvancesForNarrowAndWideLatinLetters() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(context)
        fun codeWidth(letter: String): Double {
            val source = "```text\n${letter.repeat(160)}\n```"
            val param = MarklineParam(source, MLSize(500f, TypedValue.COMPLEX_UNIT_DIP), MLSize(24f, TypedValue.COMPLEX_UNIT_DIP), fontName = "sans")
            return requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
                document.getBlockContainers().single().contentWidth.toDouble()
            }
        }
        val narrow = codeWidth("i")
        val wide = codeWidth("W")
        assertTrue("Fixture must overflow so viewport width cannot hide variable advances", narrow > 500)
        assertEquals("Code must use a real monospace font for shaping", narrow, wide, 0.1)
    }
}
