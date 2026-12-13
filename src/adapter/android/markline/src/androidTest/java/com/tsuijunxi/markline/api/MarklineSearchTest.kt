//
//  MarklineSearchTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.view.BlockContainerView

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.text.TextPaint
import android.util.TypedValue
import android.view.View
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger

@RunWith(AndroidJUnit4::class)
class MarklineSearchTest {
    @Test fun codeGeometryPreservesFractionalMonospaceAdvances() {
        val body = "M".repeat(64)
        val font = com.tsuijunxi.markline.native_.graphic.Font.create("monospace", 0, kotlin.math.round(16f * 0.9f))
        val paint = TextPaint(Paint.ANTI_ALIAS_FLAG or Paint.SUBPIXEL_TEXT_FLAG or Paint.LINEAR_TEXT_FLAG)
        paint.typeface = font.getTypeface()
        paint.textSize = font.getSize()
        val measuredWidth = paint.measureText(body)
        build("```text\n$body\n```", MarklineStyle(showsCodeBlockLineNumbers = false)).use { document ->
            val block = document.getCodeBlocks().single()
            assertEquals(kotlin.math.ceil(measuredWidth), block.contentWidth, 0.1f)
            assertEquals(measuredWidth, document.findText(body).single().fragments.single().width, 0.1f)
        }
    }
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private fun main(block: () -> Unit) {
        var failure: Throwable? = null
        instrumentation.runOnMainSync { try { block() } catch (error: Throwable) { failure = error } }
        failure?.let { throw it }
    }
    private fun build(text: String, style: MarklineStyle = MarklineStyle()): MarklineDocument {
        MarklineEngine.init(instrumentation.targetContext.applicationContext as Application)
        return requireNotNull(MarklineEngine.buildDocument(MarklineParam(text, MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), layoutStyle = style)))
    }
    private fun paint(view: MarklineView, document: MarklineDocument): IntArray {
        val width = (document.getWidth().coerceAtLeast(1) * screenDensity).toInt()
        val height = (document.getHeight().coerceAtLeast(1) * screenDensity).toInt()
        view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
        view.layout(0, 0, width, height)
        val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
        view.draw(Canvas(bitmap))
        val pixels = IntArray(width * height)
        bitmap.getPixels(pixels, 0, width, 0, 0, width, height); bitmap.recycle()
        return pixels
    }

    @Test fun concurrentQueriesOfOnePublishedDocumentDoNotShareMutableState() {
        build("Alpha alpha Straße STRASSE é é").use { document ->
            val workers = Executors.newFixedThreadPool(4)
            val done = CountDownLatch(4)
            val failures = AtomicInteger()
            try {
                repeat(4) { workers.execute {
                    try { repeat(20) { for (query in listOf("alpha", "strasse", "é")) if (document.findText(query, false).size != 2) failures.incrementAndGet() } }
                    catch (error: Throwable) { failures.incrementAndGet() }
                    finally { done.countDown() }
                } }
                assertTrue(done.await(10, TimeUnit.SECONDS))
                assertEquals(0, failures.get())
            } finally { workers.shutdownNow() }
        }
    }

    @Test fun renderedSearchCrossesInlineStylesWithoutSearchingLinkMetadata() {
        build("[Guide](https://example.com \"title words\") **bold** &amp; plain").use { document ->
            val matches = document.findText("Guide bold & plain")
            assertEquals(1, matches.size)
            assertEquals("Guide bold & plain", matches.single().selectedText)
            listOf("example.com", "title words", "&amp;").forEach { assertTrue(document.findText(it).isEmpty()) }
        }
    }
    @Test fun canonicalUnicodeCaseFoldingDoesNotMatchInsideAGrapheme() {
        build("Straße STRASSE σς ΣΣ é é 👩‍💻").use { document ->
            assertEquals(listOf("Straße", "STRASSE"), document.findText("strasse", false).map { it.selectedText })
            assertEquals(2, document.findText("σσ", false).size)
            assertEquals(2, document.findText("é").size)
            assertTrue(document.findText("́").isEmpty())
            assertTrue(document.findText("👩").isEmpty())
            assertEquals(1, document.findText("👩‍💻").size)
        }
        build("sß").use { assertEquals(listOf("ß"), it.findText("ss", false).map { match -> match.selectedText }) }
    }
    @Test fun wrappedCodeAndRTLResultsKeepGeometryAndExcludeFencesAndNumbers() {
        build("שלום עולם\n\n```cpp\nalpha beta gamma repeated repeated repeated\nreturn alpha;\n```", MarklineStyle(wrapsCodeBlockLines = true)).use { document ->
            val matches = document.findText("alpha")
            assertEquals(2, matches.size)
            matches.forEach { match ->
                assertTrue(match.sourceEnd > match.sourceStart)
                assertTrue(match.fragments.isNotEmpty())
                assertTrue(match.fragments.all { it.height > 0 && it.blockContainerIdentifier.isNotEmpty() })
            }
            assertEquals(1, document.findText("שלום עולם").size)
            assertTrue(document.findText("```").isEmpty())
            assertTrue(document.findText("1").isEmpty())
        }
    }
    @Test fun tableMatchesCannotCrossCellBoundaries() {
        build("| Left | Right |\n|---|---|\n| Alpha | Beta |\n| Alpha | Gamma |").use { document ->
            assertEquals(2, document.findText("Alpha").size)
            assertTrue(document.findText("Alpha Beta").isEmpty())
        }
    }
    @Test fun limitsSelectionAndReplacementHaveIndependentState() {
        build("one one one").use { document ->
            val backgroundMatches = document.findText("one")
            assertEquals(2, document.findText("one", limit = 2).size)
            assertTrue(document.findText("one", limit = 0).isEmpty())
            assertTrue(document.findText("").isEmpty())
            build("replacement").use { next -> main {
                val view = MarklineView(instrumentation.targetContext); view.mountDocument(document)
                paint(view, document)
                assertTrue(view.applySearchResults(document, backgroundMatches))
                assertEquals(3, view.searchMatches.size)
                assertTrue(view.selectAllText())
                val selection = view.selectedText
                assertEquals(2, view.highlightText("one", limit = 2))
                view.activeSearchResultIndex = 1
                assertEquals(selection, view.selectedText)
                assertEquals(1, view.activeSearchResultIndex)
                view.mountDocument(next)
                assertFalse(view.applySearchResults(document, backgroundMatches))
                assertTrue(view.searchMatches.isEmpty())
                assertEquals(-1, view.activeSearchResultIndex)
                assertEquals(3, document.findText("one").size)
                view.release()
            } }
        }
        val closed = build("one"); closed.close(); assertTrue(closed.findText("one").isEmpty())
    }
    @Test fun highlightAndEmphasisChangePixelsAndClearingRestoresTheOriginal() {
        build("Find alpha and alpha.").use { document -> main {
            val view = MarklineView(instrumentation.targetContext); view.mountDocument(document)
            val before = paint(view, document)
            assertEquals(2, view.highlightText("alpha"))
            val highlighted = paint(view, document)
            assertFalse(before.contentEquals(highlighted))
            view.activeSearchResultIndex = 0
            assertFalse(highlighted.contentEquals(paint(view, document)))
            view.clearSearchHighlights()
            assertArrayEquals(before, paint(view, document))
            view.release()
        } }
    }
    @Test fun horizontallyHiddenCodeMatchIsClippedUntilTheBodyScrollsIntoView() {
        build("```cpp\nprefix prefix prefix prefix prefix prefix prefix target\n```").use { document -> main {
            val view = MarklineView(instrumentation.targetContext); view.mountDocument(document)
            val before = paint(view, document)
            assertEquals(1, view.highlightText("target"))
            assertArrayEquals(before, paint(view, document))
            val host = view.getChildAt(0) as BlockContainerView
            val maximum = (host.scrollView.getChildAt(0).width - host.scrollView.width).coerceAtLeast(0)
            assertTrue(maximum > 0)
            host.scrollView.scrollTo(maximum, 0)
            assertEquals(maximum, host.scrollView.scrollX)
            view.clearSearchHighlights()
            val scrolled = paint(view, document)
            view.highlightText("target")
            assertFalse(scrolled.contentEquals(paint(view, document)))
            view.release()
        } }
    }
}
