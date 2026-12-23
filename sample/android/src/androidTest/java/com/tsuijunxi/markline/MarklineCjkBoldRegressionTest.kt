//
//  MarklineCjkBoldRegressionTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.os.Build
import android.text.TextPaint
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.api.MarklineSelectionRect
import com.tsuijunxi.markline.native_.graphic.AndroidFontCatalogHost
import com.tsuijunxi.markline.native_.graphic.AndroidRetainedGlyphCanvasBackend
import com.tsuijunxi.markline.native_.graphic.FontStyle
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import kotlin.math.ceil

@RunWith(AndroidJUnit4::class)
class MarklineCjkBoldRegressionTest {
    private val phrase = "中文粗体测试"
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private val application get() = instrumentation.targetContext.applicationContext as Application

    private data class Rendered(val bitmap: Bitmap, val fragments: List<MarklineSelectionRect>)

    private fun render(markdown: String, text: String, style: FontStyle = FontStyle.Regular): Rendered {
        MarklineEngine.init(application)
        val param = MarklineParam(markdown, MLSize(360f, TypedValue.COMPLEX_UNIT_DIP), MLSize(32f, TypedValue.COMPLEX_UNIT_DIP), fontStyle = style.value, foregroundColor = Color.BLACK)
        return requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
            assertEquals(text, document.getRawContent()?.trim())
            val fragments = document.findText(text).single().fragments
            val bitmap = Bitmap.createBitmap(ceil(360 * screenDensity.toDouble()).toInt(), ceil(document.getHeight() * screenDensity.toDouble()).toInt().coerceAtLeast(1), Bitmap.Config.ARGB_8888)
            try {
                instrumentation.runOnMainSync {
                    val view = com.tsuijunxi.markline.api.MarklineView(application)
                    try {
                        assertTrue(view.adoptDocument(document.retain()))
                        view.measure(android.view.View.MeasureSpec.makeMeasureSpec(bitmap.width, android.view.View.MeasureSpec.EXACTLY),
                            android.view.View.MeasureSpec.makeMeasureSpec(bitmap.height, android.view.View.MeasureSpec.EXACTLY))
                        view.layout(0, 0, bitmap.width, bitmap.height)
                        view.draw(Canvas(bitmap))
                    } finally { view.release() }
                }
                Rendered(bitmap, fragments)
            } catch (error: Throwable) {
                bitmap.recycle()
                throw error
            }
        }
    }

    private fun ink(bitmap: Bitmap): Long {
        val pixels = IntArray(bitmap.width * bitmap.height)
        bitmap.getPixels(pixels, 0, bitmap.width, 0, 0, bitmap.width, bitmap.height)
        return pixels.fold(0L) { sum, color -> sum + (color ushr 24) }
    }

    private fun save(bitmap: Bitmap, name: String) {
        val folder = File(application.getExternalFilesDir(null), "cjk-bold").apply { mkdirs() }
        val preview = Bitmap.createBitmap(bitmap.width, bitmap.height, Bitmap.Config.ARGB_8888)
        try {
            Canvas(preview).apply { drawColor(Color.WHITE); drawBitmap(bitmap, 0f, 0f, null) }
            File(folder, name).outputStream().use { assertTrue(preview.compress(Bitmap.CompressFormat.PNG, 100, it)) }
        } finally { preview.recycle() }
    }

    @Test fun chineseMarkdownBoldProducesHeavierInkWithoutMovingFallbackSelection() {
        val plain = render(phrase, phrase)
        val bold = render("**$phrase**", phrase)
        try {
            save(plain.bitmap, "regular.png")
            save(bold.bitmap, "bold.png")
            assertTrue("Chinese bold must add visible ink", ink(bold.bitmap) > ink(plain.bitmap) * 1.05)
            if (!File("/system/fonts/NotoSansCJK-Bold.ttc").isFile && !File("/system/fonts/NotoSansCJK-Bold.otf").isFile) {
                assertEquals(plain.fragments.size, bold.fragments.size)
                plain.fragments.zip(bold.fragments).forEach { (a, b) ->
                    assertEquals(a.x, b.x, 0.01f)
                    assertEquals(a.y, b.y, 0.01f)
                    assertEquals(a.width, b.width, 0.01f)
                    assertEquals(a.height, b.height, 0.01f)
                }
            }
        } finally { plain.bitmap.recycle(); bold.bitmap.recycle() }
    }

    @Test fun headingsAndMixedChineseLatinBoldRemainPaintableAndSearchable() {
        val text = "$phrase Markline"
        for ((name, source) in listOf("heading" to "# $phrase", "mixed" to "**$text**")) {
            val result = render(source, if (name == "heading") phrase else text)
            try { assertTrue(ink(result.bitmap) > 0); save(result.bitmap, "$name.png") }
            finally { result.bitmap.recycle() }
        }
    }

    @Test fun emojiDoesNotReceiveSyntheticBoldStroke() {
        val text = "\uD83D\uDE00"
        val plain = render(text, text)
        val bold = render(text, text, FontStyle.Bold)
        try { assertTrue("Color glyph pixels must stay unchanged", plain.bitmap.sameAs(bold.bitmap)) }
        finally { plain.bitmap.recycle(); bold.bitmap.recycle() }
    }

    @Test fun retainedGlyphStrokeThickensSameGlyphAndRestoresPaint() {
        assumeTrue(Build.VERSION.SDK_INT >= 31)
        MarklineEngine.init(application)
        val asset = "system-font/NotoSansCJK-Regular.ttc"
        val id = requireNotNull(AndroidFontCatalogHost.stableFontId(asset))
        val glyph = AndroidFontCatalogHost.shapeFirstGlyph(asset, "中")
        assertTrue(glyph > 0)
        val bitmaps = listOf(0f, 2f).map { stroke ->
            val bitmap = Bitmap.createBitmap(96, 96, Bitmap.Config.ARGB_8888)
            val paint = TextPaint().apply { color = Color.BLACK; style = Paint.Style.STROKE; strokeWidth = 7f; strokeJoin = Paint.Join.BEVEL; textSkewX = 0.25f; isFakeBoldText = true }
            assertEquals(AndroidRetainedGlyphCanvasBackend.DRAWN, AndroidRetainedGlyphCanvasBackend.draw(Canvas(bitmap), paint, intArrayOf(glyph), floatArrayOf(16f, 70f), id, AndroidFontCatalogHost.generation(), AndroidFontCatalogHost.fontResolver(), 48f, stroke))
            assertEquals(Paint.Style.STROKE, paint.style)
            assertEquals(7f, paint.strokeWidth, 0f)
            assertEquals(Paint.Join.BEVEL, paint.strokeJoin)
            assertEquals(0.25f, paint.textSkewX, 0f)
            assertTrue(paint.isFakeBoldText)
            bitmap
        }
        try { assertTrue(ink(bitmaps[1]) > ink(bitmaps[0]) * 1.05) }
        finally { bitmaps.forEach { it.recycle() } }
    }

    @Test fun pathStrokeThickensInkAndDoesNotLeakIntoNextPlainDraw() {
        val target = Bitmap.createBitmap(96, 96, Bitmap.Config.ARGB_8888)
        val graphics = Graphics2D(application, Canvas(target))
        graphics.setColor(Color.BLACK)
        val bitmaps = listOf(0f, 2f, 0f).map { stroke ->
            target.eraseColor(Color.TRANSPARENT)
            assertEquals(Graphics2D.GLYPH_PATH_DRAWN, graphics.drawGlyphPathCommands(intArrayOf(0, 1, 1, 4), floatArrayOf(16f, 70f, 48f, 16f, 80f, 70f), stroke))
            requireNotNull(target.copy(Bitmap.Config.ARGB_8888, false))
        }
        try {
            assertTrue(ink(bitmaps[1]) > ink(bitmaps[0]) * 1.02)
            assertTrue(bitmaps[0].sameAs(bitmaps[2]))
            assertEquals(Graphics2D.GLYPH_PATH_INVALID_COMMANDS, graphics.drawGlyphPathCommands(intArrayOf(0), floatArrayOf(1f, 2f), Float.NaN))
        } finally { bitmaps.forEach { it.recycle() }; target.recycle() }
    }
}
