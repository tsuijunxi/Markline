//
//  MarklineSummaryTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Activity
import android.app.Application
import android.content.ClipboardManager
import android.content.ClipData
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.SystemClock
import android.util.TypedValue
import android.view.MotionEvent
import android.view.View
import android.view.accessibility.AccessibilityManager
import android.view.accessibility.AccessibilityNodeInfo
import android.widget.FrameLayout
import android.widget.ScrollView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

@RunWith(AndroidJUnit4::class)
class MarklineSummaryTest {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private fun main(block: () -> Unit) {
        var failure: Throwable? = null
        instrumentation.runOnMainSync { try { block() } catch (error: Throwable) { failure = error } }
        failure?.let { throw it }
    }
    private fun build(text: String, style: MarklineStyle = MarklineStyle()): MarklineDocument {
        MarklineInitializer.init(instrumentation.targetContext.applicationContext as Application)
        return requireNotNull(MarklineEngine.buildDocument(MarklineParam(text, MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), layoutStyle = style)))
    }
    private fun entries(view: MarklineView): List<Pair<Int, AccessibilityNodeInfo>> {
        val helper = MarklineView::class.java.getDeclaredField("accessibilityHelper").let { it.isAccessible = true; it.get(view) }
        val ids = mutableListOf<Int>()
        helper.javaClass.getDeclaredMethod("getVisibleVirtualViews", MutableList::class.java).let { it.isAccessible = true; it.invoke(helper, ids) }
        return ids.map { it to requireNotNull(view.accessibilityNodeProvider.createAccessibilityNodeInfo(it)) }
    }
    private fun paint(view: MarklineView): IntArray {
        val width = (200 * screenDensity).toInt()
        val height = kotlin.math.ceil(view.displayHeight * screenDensity).toInt().coerceAtLeast(1)
        view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
        view.layout(0, 0, width, height)
        val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
        view.draw(Canvas(bitmap))
        val pixels = IntArray(width * height)
        bitmap.getPixels(pixels, 0, width, 0, 0, width, height); bitmap.recycle()
        return pixels
    }
    private fun withView(source: String, style: MarklineStyle = MarklineStyle(), block: (Activity, MarklineView, MarklineDocument, ScrollView) -> Unit) {
        build(source, style).use { document ->
            val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            val activity = instrumentation.startActivitySync(intent)
            lateinit var view: MarklineView
            lateinit var scroll: ScrollView
            main {
                scroll = ScrollView(activity)
                view = MarklineView(activity); view.bindMarklineDocument(document)
                scroll.addView(view, FrameLayout.LayoutParams((200 * screenDensity).toInt(), FrameLayout.LayoutParams.WRAP_CONTENT))
                activity.setContentView(scroll)
            }
            instrumentation.waitForIdleSync()
            try { block(activity, view, document, scroll) } finally { main { view.release(); activity.finish() }; instrumentation.waitForIdleSync() }
        }
    }

    @Test fun summaryUsesVisualRowsWithoutMutatingPublication() {
        build("**First** [link](https://example.com)\n\nSecond paragraph\n\nThird paragraph").use { document ->
            val original = document.getRawContent()
            val summary = document.getSummary(1)
            assertTrue(summary.truncated)
            assertEquals(3, summary.lineCount)
            assertEquals("First link", summary.text)
            assertTrue(summary.contentHeight > 0 && summary.contentHeight < document.getHeight())
            assertFalse(document.getSummary(0).truncated)
            assertFalse(document.getSummary(100).truncated)
            assertEquals(original, document.getRawContent())
            assertEquals(1, document.findText("Third paragraph").size)
        }
    }
    @Test fun widthRelayoutRecomputesThePrefixWithoutExpanding() = withView(
        "A long first paragraph with enough words to wrap across several display lines before the hidden tail.\n\nHidden tail"
    ) { _, view, _, _ ->
        var old = ""
        main { view.summaryLineLimit = 1; old = entries(view).first().second.contentDescription.toString() }
        instrumentation.waitForIdleSync()
        val adopted = CountDownLatch(1)
        main {
            view.summaryChangeHandler = { _, _ ->
                if (entries(view).first().second.contentDescription.length < old.length) adopted.countDown()
            }
            view.layoutParams = view.layoutParams.apply { width = (90 * screenDensity).toInt() }
        }
        assertTrue(adopted.await(10, TimeUnit.SECONDS))
        main {
            assertTrue(view.isSummaryCollapsed)
            assertEquals(1, view.summaryLineLimit)
            val current = entries(view).first().second.contentDescription.toString()
            assertTrue(current.length < old.length)
            assertFalse(current.contains("Hidden"))
        }
    }
    @Test fun collapsingAtTheBottomReturnsThePreviewToTheViewport() = withView(
        "# Top\n\n" + "Paragraph before the end.\n\n".repeat(40)
    ) { _, view, _, scroll ->
        main { view.summaryLineLimit = 1; view.summaryExpanded = true }
        instrumentation.waitForIdleSync()
        main {
            scroll.scrollTo(0, scroll.getChildAt(0).height)
            assertTrue(scroll.scrollY > 0)
            view.summaryExpanded = false
        }
        instrumentation.waitForIdleSync()
        main { assertTrue(view.isSummaryCollapsed); assertEquals(0, scroll.scrollY) }
    }
    @Test fun codeBlankRowsAndParallelTableCellsAreCountedOnce() {
        build("```text\nalpha\n\nomega\n```").use { document ->
            val first = document.getSummary(1); val second = document.getSummary(2)
            assertEquals(3, first.lineCount)
            assertTrue(second.truncated)
            assertTrue(second.contentHeight > first.contentHeight)
            assertFalse(second.text.contains("omega"))
        }
        build("| A | B |\n|---|---|\n| C | D |\n| E | F |").use { document ->
            val row = document.getSummary(1)
            assertEquals(3, row.lineCount)
            assertTrue(row.text.contains("A") && row.text.contains("B"))
            assertFalse(row.text.contains("C"))
        }
    }
    @Test fun imageRowsAreAtomicAndIncludeOnlyAlternativeText() {
        build("![Diagram](https://example.com/summary.png)\n\nHidden paragraph").use { document ->
            val summary = document.getSummary(1)
            assertTrue(summary.truncated)
            assertEquals(2, summary.lineCount)
            assertEquals("Diagram", summary.text)
            val image = document.getAccessibilityNodes().first { it.role == MarklineAccessibilityRole.IMAGE }
            assertTrue(summary.contentHeight + 0.01f >= image.y + image.height)
        }
        build("| A | B |\n|---|---|\n| ![Diagram](https://example.com/table-summary.png) | Neighbor text wraps across several lines in this cell. |\n| HiddenTail | HiddenTail |").use { table ->
            val summary = table.getSummary(2)
            val image = table.getAccessibilityNodes().first { it.role == MarklineAccessibilityRole.IMAGE }
            assertTrue(summary.contentHeight + 0.01f >= image.y + image.height)
            assertFalse(summary.text.contains("HiddenTail"))
        }
    }
    @Test fun disclosureUsesRealProviderActionsAndInvalidatesHiddenTargets() {
        instrumentation.uiAutomation
        withView("[Visible](https://example.com)\n\nHIDDEN second\n\nHIDDEN third") { activity, view, document, _ -> main {
            assertTrue((activity.getSystemService(Context.ACCESSIBILITY_SERVICE) as AccessibilityManager).isEnabled)
            val old = entries(view).first().first
            view.summaryLineLimit = 1
            paint(view)
            assertTrue(view.isSummaryCollapsed)
            assertTrue(view.displayHeight < document.getHeight() + 44)
            val info = entries(view)
            assertEquals(2, info.size)
            assertFalse(info.first().second.contentDescription.contains("HIDDEN"))
            val provider = view.accessibilityNodeProvider
            assertFalse(provider.performAction(old, AccessibilityNodeInfo.ACTION_CLICK, null))
            val more = info.last()
            assertEquals("Show more", more.second.contentDescription.toString())
            assertTrue(provider.performAction(more.first, AccessibilityNodeInfo.ACTION_CLICK, null))
            paint(view)
            assertFalse(view.isSummaryCollapsed)
            assertEquals(document.getHeight() + 44f, view.displayHeight, 0.01f)
            val less = entries(view).last()
            assertEquals("Show less", less.second.contentDescription.toString())
            assertTrue(provider.performAction(less.first, AccessibilityNodeInfo.ACTION_CLICK, null))
            assertTrue(view.isSummaryCollapsed)
        } }
    }
    @Test fun previewBlocksSelectionSearchAndCodeCopyUntilTappedToExpand() = withView(
        "```cpp\nint first = 1;\nint second = 2;\n```", MarklineStyle(showsCodeBlockCopyButton = true)
    ) { activity, view, document, _ -> main {
        val matches = document.findText("int")
        assertTrue(view.selectAllText())
        view.summaryLineLimit = 1
        paint(view)
        assertEquals("", view.selectedText)
        assertFalse(view.selectAllText())
        assertFalse(view.applySearchResults(document, matches))
        assertEquals(0, view.highlightText("int"))
        assertFalse(view.copyCodeBlock(document.getCodeBlocks().single().identifier))
        val clipboard = activity.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
        clipboard.setPrimaryClip(ClipData.newPlainText(null, "sentinel"))
        val x = view.width - 12f * screenDensity
        val y = 10f * screenDensity
        val time = SystemClock.uptimeMillis()
        for (action in listOf(MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP)) {
            val event = MotionEvent.obtain(time, time + 30, action, x, y, 0)
            view.dispatchTouchEvent(event); event.recycle()
        }
        assertTrue(view.summaryExpanded)
        assertEquals("sentinel", clipboard.primaryClip?.getItemAt(0)?.text.toString())
        assertTrue(view.applySearchResults(document, matches))
        assertTrue(view.selectAllText())
        assertTrue(view.selectedText.contains("second"))
    } }
    @Test fun rebindingKeepsTheModeAndRecomputesThePreviewAndHeightNotification() {
        build("Old\n\nHidden old").use { first -> build("New\n\nHidden new").use { next -> main {
            val view = MarklineView(instrumentation.targetContext); view.bindMarklineDocument(first)
            view.summaryLineLimit = 1
            var changes = 0
            view.summaryChangeHandler = { expanded, height -> assertFalse(expanded); assertTrue(height > 0); changes++ }
            view.bindMarklineDocument(next)
            paint(view)
            assertEquals(1, view.summaryLineLimit)
            assertTrue(view.isSummaryCollapsed)
            assertEquals("New", entries(view).first().second.contentDescription.toString())
            assertEquals(1, changes)
            view.summaryChangeHandler = null
            view.summaryLineLimit = 0
            assertFalse(view.isSummaryCollapsed)
            assertEquals(next.getHeight().toFloat(), view.displayHeight, 0.01f)
            view.release()
        } } }
    }
    @Test fun hiddenNativeContentDoesNotChangePreviewPixels() {
        build("Visible text.\n\nHIDDEN heading\n\nTail").use { first ->
            build("Visible text.\n\n```cpp\nint HIDDEN = 42;\n```\n\nTail").use { second -> main {
                val a = MarklineView(instrumentation.targetContext); a.bindMarklineDocument(first); a.summaryLineLimit = 1
                val b = MarklineView(instrumentation.targetContext); b.bindMarklineDocument(second); b.summaryLineLimit = 1
                assertEquals(a.displayHeight, b.displayHeight, 0.01f)
                assertArrayEquals(paint(a), paint(b))
                a.summaryExpanded = true
                assertTrue(a.displayHeight > b.displayHeight)
                a.release(); b.release()
            } }
        }
    }
    @Test fun closedAndShortDocumentsHaveNoUnnecessaryDisclosure() {
        build("short").use { document -> main {
            val view = MarklineView(instrumentation.targetContext); view.bindMarklineDocument(document)
            view.summaryLineLimit = 3
            assertFalse(view.isSummaryCollapsed)
            assertEquals(document.getHeight().toFloat(), view.displayHeight, 0.01f)
            assertFalse(entries(view).any { it.second.contentDescription.toString().startsWith("Show ") })
            view.release()
        } }
        val closed = build("text"); closed.close()
        assertEquals(MarklineSummary("", 0f, 0, false), closed.getSummary(1))
    }
}
