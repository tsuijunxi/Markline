package com.tsuijunxi.markline.api

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File

@RunWith(AndroidJUnit4::class)
class MarklineLazyGrammarTest {
    private fun loaded(): Set<String> = Regex("libmarkline_ts_([a-z]+)\\.so")
        .findAll(File("/proc/self/maps").readText()).map { it.groupValues[1] }.toSet()

    @Test fun plainTextLoadsNoGrammarAndCodeLoadsOnlyItsLanguageWithHighlighting() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(context)
        fun build(source: String): MarklineDocument = requireNotNull(MarklineEngine.buildDocument(
            MarklineParam(source, MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(20f, TypedValue.COMPLEX_UNIT_DIP),
                layoutStyle = MarklineStyle(showsCodeBlockLineNumbers = false, codeBackgroundColor = Color.WHITE,
                    codePlainColor = Color.BLACK, codeKeywordColor = Color.MAGENTA,
                    codeStringColor = Color.MAGENTA, codeNumberColor = Color.MAGENTA))))
        build("Plain **text** without code.").close()
        assertEquals(emptySet<String>(), loaded())
        val samples = linkedMapOf(
            "json" to "{\"value\":42,\"enabled\":true}",
            "javascript" to "const value = 42;",
            "typescript" to "const value: number = 42;",
            "python" to "value = 42",
            "c" to "int value = 42;",
            "cpp" to "const int value = 42;")
        for ((language, code) in samples) {
            build("```$language\n$code\n```\n").use { document ->
                // The worker keeps only its active parser; previous language tables
                // must be unloaded while the frozen highlight captures stay usable.
                assertEquals("Unexpected retained grammar for $language", setOf(language), loaded())
                val bitmap = Bitmap.createBitmap((320 * screenDensity).toInt(),
                    (document.getHeight() * screenDensity).toInt().coerceAtLeast(1), Bitmap.Config.ARGB_8888)
                val canvas = Canvas(bitmap)
                val graphics = Graphics2D(context, canvas)
                var failure: Throwable? = null
                try {
                    instrumentation.runOnMainSync {
                        try {
                            canvas.scale(screenDensity, screenDensity)
                            assertTrue(document.paintFullPlan(graphics, 0, 0))
                        } catch (error: Throwable) { failure = error }
                    }
                    failure?.let { throw it }
                    assertTrue("No highlighted pixels for $language", (0 until bitmap.height).any { y ->
                        (0 until bitmap.width).any { x ->
                            val pixel = bitmap.getPixel(x, y)
                            Color.alpha(pixel) > 0 && Color.red(pixel) > 150 && Color.blue(pixel) > 150 && Color.green(pixel) < 120
                        }
                    })
                } finally { graphics.releaseCommittedTextBitmap(); bitmap.recycle() }
            }
        }
    }
}
