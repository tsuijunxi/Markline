//
//  MarklineInstanceStyleTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.Callable
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit

@RunWith(AndroidJUnit4::class)
class MarklineInstanceStyleTest {
    private val code = "```text\nvalue\n```"

    private fun application(): Application {
        val app = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(app)
        return app
    }

    private fun param(style: MarklineStyle? = null) = MarklineParam(
        code, MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), layoutStyle = style
    )

    private fun applyGlobal(s: MarklineStyle) {
        MarklineConfig.setTableBorderWidth(s.tableBorderWidth.toFloat())
        MarklineConfig.setTableBorderColor(s.tableBorderColor)
        MarklineConfig.setTableCellInsets(s.tableCellInsets.top.toInt(), s.tableCellInsets.left.toInt(), s.tableCellInsets.bottom.toInt(), s.tableCellInsets.right.toInt())
        MarklineConfig.setQuoteLeftRuleWidth(s.quoteLeftRuleWidth.toFloat())
        MarklineConfig.setQuoteLeftRuleBackgroundColor(s.quoteLeftRuleBackgroundColor)
        MarklineConfig.setQuoteContentInsets(s.quoteContentInsets.top.toInt(), s.quoteContentInsets.left.toInt(), s.quoteContentInsets.bottom.toInt(), s.quoteContentInsets.right.toInt())
        MarklineConfig.setQuoteForegroundColor(s.quoteForegroundColor)
        MarklineConfig.setLinkForegroundColor(s.linkForegroundColor)
        MarklineConfig.setCodeBackgroundColor(s.codeBackgroundColor)
        MarklineConfig.setCodeContentInsets(s.codeContentInsets.top.toInt(), s.codeContentInsets.left.toInt(), s.codeContentInsets.bottom.toInt(), s.codeContentInsets.right.toInt())
        MarklineConfig.setShowsCodeBlockLineNumbers(s.showsCodeBlockLineNumbers)
        MarklineConfig.setListLeftPadding(s.listLeftPadding.toFloat())
        MarklineConfig.setStrikeThroughBorderWidth(s.strikeThroughBorderWidth.toFloat())
        MarklineConfig.setStrikeThroughColor(s.strikeThroughColor)
        MarklineConfig.setUnderlineBorderWidth(s.underlineBorderWidth.toFloat())
        MarklineConfig.setUnderlineBottomPaddingFactor(s.underlineBottomPaddingFactor.toFloat())
        MarklineConfig.setUnderlineColor(s.underlineColor)
    }

    @Test fun atomicGlobalSnapshotRoundTripsEveryPublicStyleField() {
        application()
        val original = MarklineConfig.snapshot()
        val expected = MarklineStyle(2.0, Color.RED, MarklineInsets(1.0, 2.0, 3.0, 4.0), 3.0,
            Color.GREEN, MarklineInsets(4.0, 3.0, 2.0, 1.0), Color.YELLOW, Color.BLUE, Color.CYAN,
            MarklineInsets(2.0, 4.0, 6.0, 8.0), false, 9.0, 2.0, Color.MAGENTA, 3.0, 2.0, Color.RED)
        try {
            applyGlobal(expected)
            assertEquals(expected, MarklineConfig.snapshot())
            applyGlobal(original)
            assertEquals(Color.CYAN, expected.codeBackgroundColor)
        } finally {
            applyGlobal(original)
        }
    }

    @Test fun defaultStyleIsCapturedAndSurvivesParameterCopiesAndWidthRebuild() {
        application()
        val original = MarklineConfig.snapshot()
        try {
            MarklineConfig.setCodeContentInsets(6, 4, 8, 4)
            val first = requireNotNull(MarklineEngine.buildDocument(param()))
            first.use {
                val captured = requireNotNull(first.param.layoutStyle)
                assertEquals(MarklineInsets(6.0, 4.0, 8.0, 4.0), captured.codeContentInsets)
                MarklineConfig.setCodeContentInsets(40, 4, 40, 4)
                val request = first.param.withMaxWidth(MLSize(180f, TypedValue.COMPLEX_UNIT_DIP)).withContent(code)
                assertEquals(captured, request.layoutStyle)
                requireNotNull(MarklineEngine.buildDocument(request)).use { rebuilt ->
                    assertEquals(first.getHeight(), rebuilt.getHeight())
                    assertEquals(captured, rebuilt.param.layoutStyle)
                }
                requireNotNull(MarklineEngine.buildDocument(param())).use { inherited ->
                    assertTrue(inherited.getHeight() > first.getHeight() + 50)
                }
            }
        } finally {
            applyGlobal(original)
        }
    }

    @Test fun concurrentStylesChangeNativeGeometryAndPixelsWithoutChangingGlobals() {
        val app = application()
        val original = MarklineConfig.snapshot()
        val pool = Executors.newFixedThreadPool(4)
        try {
            val styles = (0 until 8).map { index -> original.copy(
                codeBackgroundColor = if (index % 2 == 0) Color.RED else Color.BLUE,
                codeContentInsets = MarklineInsets(index * 3.0, 0.0, index * 3.0, 0.0)
            ) }
            val futures = styles.map { style -> pool.submit(Callable { requireNotNull(MarklineEngine.buildDocument(param(style))) }) }
            val documents = futures.map { it.get(20, TimeUnit.SECONDS) }
            try {
                assertEquals(original, MarklineConfig.snapshot())
                documents.forEachIndexed { index, document ->
                    assertEquals(styles[index], document.param.layoutStyle)
                    if (index > 0) assertTrue(document.getHeight() > documents[index - 1].getHeight())
                    val density = app.resources.displayMetrics.density
                    val width = kotlin.math.ceil(document.param.logicalMaxWidth() * density).toInt()
                    val height = kotlin.math.ceil(document.getHeight().coerceAtLeast(1) * density.toDouble()).toInt()
                    val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
                    InstrumentationRegistry.getInstrumentation().runOnMainSync {
                        assertTrue(document.paintDocument(Graphics2D(app, Canvas(bitmap)), 0, 0))
                    }
                    val pixels = IntArray(bitmap.width * bitmap.height)
                    bitmap.getPixels(pixels, 0, bitmap.width, 0, 0, bitmap.width, bitmap.height)
                    assertTrue("style $index did not reach the native canvas", pixels.any { it == styles[index].codeBackgroundColor })
                    assertFalse(pixels.any { it == if (index % 2 == 0) Color.BLUE else Color.RED })
                    bitmap.recycle()
                }
            } finally {
                documents.forEach { it.close() }
            }
        } finally {
            pool.shutdownNow()
            assertTrue(pool.awaitTermination(20, TimeUnit.SECONDS))
        }
    }

    @Test fun streamKeepsItsInitialStyleAndParametersAfterGlobalAndCallerChanges() {
        application()
        val original = MarklineConfig.snapshot()
        MarklineConfig.setCodeContentInsets(5, 0, 7, 0)
        val initialStyle = MarklineConfig.snapshot()
        val input = param()
        val stream = MarklineStream(input)
        try {
            input.enableSemanticContentRightToLeft = true
            MarklineConfig.setCodeContentInsets(40, 0, 40, 0)
            val delivered = CountDownLatch(1)
            var result: MarklineDocument? = null
            stream.appendChunk(code) { result = it.document; delivered.countDown() }
            assertTrue(delivered.await(10, TimeUnit.SECONDS))
            requireNotNull(result).use { doc ->
                assertEquals(initialStyle, doc.param.layoutStyle)
                assertFalse(doc.param.enableSemanticContentRightToLeft)
                requireNotNull(MarklineEngine.buildDocument(param(initialStyle))).use { reference ->
                    assertEquals(reference.getHeight(), doc.getHeight())
                }
            }
        } finally {
            stream.close()
            applyGlobal(original)
        }
    }

    @Test fun invalidInstanceMetricsCannotPoisonNativeLayout() {
        application()
        val invalid = MarklineStyle(tableBorderWidth = Double.NaN, quoteLeftRuleWidth = -1.0,
            listLeftPadding = Double.POSITIVE_INFINITY, codeContentInsets = MarklineInsets(Double.NaN, -3.0, 4.0, 0.0))
        requireNotNull(MarklineEngine.buildDocument(param(invalid))).use { document ->
            assertTrue(document.getHeight() > 0)
            assertTrue(document.getHeight() < 1000)
        }
    }

    @Test fun equalColorValuesDoNotInvalidateThePreviousPaint() {
        application()
        val style = MarklineStyle(linkForegroundColor = Color.RED)
        fun linkParam(value: MarklineStyle) = param(value).withContent("[link](https://example.com)")
        requireNotNull(MarklineEngine.buildDocument(linkParam(style))).use { first ->
            requireNotNull(MarklineEngine.buildDocument(linkParam(style.copy()))).use { second ->
                val damage = requireNotNull(second.paintDamageFrom(first))
                assertEquals(0f, damage.height(), 0f)
            }
            requireNotNull(MarklineEngine.buildDocument(linkParam(style.copy(linkForegroundColor = Color.BLUE)))).use { changed ->
                assertTrue(requireNotNull(changed.paintDamageFrom(first)).height() > 0)
            }
        }
    }
}
