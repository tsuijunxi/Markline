//
//  MarklineLongSelectionTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.view.MarklineSelectionOverlay

import android.app.Activity
import android.app.Application
import android.content.Intent
import android.content.ClipboardManager
import android.content.Context
import android.util.TypedValue
import android.view.ActionMode
import android.widget.FrameLayout
import android.widget.ScrollView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.core.widget.NestedScrollView
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

class MarklineSelectionTestActivity : Activity()

@RunWith(AndroidJUnit4::class)
class MarklineLongSelectionTest {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private fun main(block: () -> Unit) = instrumentation.runOnMainSync(block)
    private fun build(content: String): MarklineDocument {
        MarklineEngine.init(instrumentation.targetContext.applicationContext as Application)
        return requireNotNull(MarklineEngine.buildDocument(MarklineParam(content,
            MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))))
    }
    private fun field(view: MarklineView, name: String): Any? = MarklineView::class.java.getDeclaredField(name).let { it.isAccessible = true; it.get(view) }
    private fun call(view: MarklineView, name: String, x: Float, y: Float) = MarklineView::class.java
        .getDeclaredMethod(name, Float::class.javaPrimitiveType, Float::class.javaPrimitiveType).let { it.isAccessible = true; it.invoke(view, x, y) }
    private fun withView(content: String, waitForIdle: Boolean = true, body: (Activity, MarklineView, MarklineDocument) -> Unit) {
        build(content).use { document ->
            val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            val activity = instrumentation.startActivitySync(intent)
            lateinit var view: MarklineView
            main { view = MarklineView(activity); view.mountDocument(document); activity.setContentView(view) }
            if (waitForIdle) instrumentation.waitForIdleSync() else Thread.sleep(700)
            try { body(activity, view, document) } finally {
                main { view.release(); activity.finish() }
                if (waitForIdle) instrumentation.waitForIdleSync()
            }
        }
    }

    @Test fun draggingOutsideContentClampsAndCanReenter() {
        build("alpha\n\nbeta").use { document ->
            val first = requireNotNull(document.createSelectAllEvent()).snapshot.fragments.first()
            val x = first.x + first.width / 2
            val y = first.y + first.height / 2
            fun move(phase: MarklineSelectionPhase, focusX: Float, focusY: Float): String =
                requireNotNull(document.createSelectionEvent(x, y, focusX, focusY, phase)).selectedText
            assertEquals("alpha", move(MarklineSelectionPhase.START, x, y))
            assertEquals("alpha", move(MarklineSelectionPhase.CHANGE, -100f, -100f))
            assertEquals("alpha\n\nbeta", move(MarklineSelectionPhase.CHANGE, 300f, document.getHeight().toFloat() + 100))
            assertEquals("alpha", move(MarklineSelectionPhase.CHANGE, x, y))
            assertEquals("alpha\n\nbeta", move(MarklineSelectionPhase.END, 300f, document.getHeight().toFloat() + 100))
        }
    }

    @Test fun coreSelectAllIncludesOverflowRTLAndDecodedTextButNotMarkdownMarkup() {
        build("[Guide](https://example.com) **bold** &amp; text\n\n```cpp\nint value = 42;\n```\n\n| A | B |\n|---|---|\n| one | two |\n\nשלום עולם").use { document ->
            val event = requireNotNull(document.createSelectAllEvent())
            assertEquals(MarklineEventOrigin.PROGRAMMATIC, event.origin)
            assertEquals(MarklineSelectionPhase.END, event.phase)
            listOf("Guide", "bold", "&", "int value = 42;", "one", "two", "שלום עולם").forEach { assertTrue(event.selectedText, event.selectedText.contains(it)) }
            listOf("https://example.com", "```", "**", "&amp;").forEach { assertFalse(event.selectedText, event.selectedText.contains(it)) }
            assertTrue(event.snapshot.fragments.any { it.blockContainerIdentifier.isNotEmpty() })
            assertTrue(event.snapshot.startPosition.sourceOffset >= 0)
            assertTrue(event.snapshot.endPosition.sourceOffset > event.snapshot.startPosition.sourceOffset)
        }
        val closed = build("closed")
        closed.close()
        assertNull(closed.createSelectAllEvent())
        build("").use { assertNull(it.createSelectAllEvent()) }
    }

    @Test fun imageSelectionCopiesPlaceholderAndCoversNativeChildren() {
        val previous = MarklineEngine.getImageLoader()
        // Load a local bitmap so the test covers a mounted, opaque native image.
        MarklineEngine.registerImageLoader(object : IImageLoader {
            override fun load(imageview: android.widget.ImageView, url: String, callback: IImageLoader.ILoadResult?) {
                val bitmap = android.graphics.Bitmap.createBitmap(120, 80, android.graphics.Bitmap.Config.ARGB_8888)
                bitmap.eraseColor(android.graphics.Color.rgb(40, 120, 80))
                imageview.setImageBitmap(bitmap)
                callback?.onLoadSuccess(120, 80)
            }
        })
        try {
            withView("<img src=\"https://example.com/image.png\" alt=\"Private alt\" width=\"120\" height=\"80\">", waitForIdle = false) { activity, view, document ->
                main {
                    val all = requireNotNull(document.createSelectAllEvent())
                    assertEquals("[图片]", all.selectedText)
                    assertEquals(1, all.snapshot.fragments.size)
                    val rect = all.snapshot.fragments.single()
                    fun centerPixel(): Int {
                        val bitmap = android.graphics.Bitmap.createBitmap(view.width, view.height, android.graphics.Bitmap.Config.ARGB_8888)
                        return try {
                            view.draw(android.graphics.Canvas(bitmap))
                            bitmap.getPixel(((rect.x + rect.width / 2) * screenDensity).toInt(), ((rect.y + rect.height / 2) * screenDensity).toInt())
                        } finally { bitmap.recycle() }
                    }
                    val before = centerPixel()
                    call(view, "beginSelectionAtViewPoint", (rect.x + rect.width / 2) * screenDensity, (rect.y + rect.height / 2) * screenDensity)
                    assertEquals("[图片]", view.selectedText)
                    view.cancelSelection()
                    assertTrue(view.selectAllText())
                    assertTrue("Selection tint must be painted above the opaque native image", before != centerPixel())
                    assertSame(field(view, "selectionOverlay"), view.getChildAt(view.childCount - 1))
                    val mode = field(view, "selectionActionMode") as ActionMode
                    assertTrue(mode.menu.performIdentifierAction(android.R.id.copy, 0))
                    assertEquals("[图片]", (activity.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).primaryClip?.getItemAt(0)?.text.toString())
                    assertTrue(document.findText("Private alt").isEmpty())
                    assertTrue(document.findText("[图片]").isEmpty())
                }
            }
        } finally {
            MarklineEngine::class.java.getDeclaredField("imageLoaderFactory").apply { isAccessible = true }.set(MarklineEngine, previous)
        }
    }

    @Test fun publicSelectionCanBeCancelledAndRejectedByTheHost() = withView("Select **this text**.") { _, view, _ ->
        main {
            assertTrue(view.selectAllText())
            assertEquals("Select this text.", view.selectedText)
            view.cancelSelection()
            assertEquals("", view.selectedText)
            view.setListener(object : MarklineViewListener {
                override fun onEvent(view: MarklineView, event: MarklineEvent) = MarklineEventDisposition.PREVENT_DEFAULT
            })
            assertFalse(view.selectAllText())
            assertEquals("", view.selectedText)
        }
    }

    @Test fun nativeMenuInvokesCustomActionOnceWithTextAndClearsSelectionFirst() = withView("Translate **this text**.") { _, view, _ ->
        main {
            view.selectionActions = listOf(MarklineSelectionAction("translate", "Translate"))
            var calls = 0
            view.selectionActionHandler = { id, text ->
                calls++
                assertEquals("translate", id)
                assertEquals("Translate this text.", text)
                assertEquals("", view.selectedText)
            }
            assertTrue(view.selectAllText())
            val mode = field(view, "selectionActionMode") as ActionMode
            assertNotNull(mode.menu.findItem(android.R.id.copy))
            assertNotNull(mode.menu.findItem(android.R.id.selectAll))
            assertTrue(mode.menu.performIdentifierAction(0x10000, 0))
            mode.menu.performIdentifierAction(0x10000, 0)
            assertEquals(1, calls)
        }
    }

    @Test fun copyUsesPlainTextAndOldMenuCannotActOnNewSelection() = withView("Copy **plain text**.") { activity, view, _ ->
        main {
            assertTrue(view.selectAllText())
            val old = field(view, "selectionActionMode") as ActionMode
            assertTrue(old.menu.performIdentifierAction(android.R.id.copy, 0))
            assertEquals("Copy plain text.", (activity.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).primaryClip?.getItemAt(0)?.text.toString())
            assertEquals("", view.selectedText)
            assertTrue(view.selectAllText())
            old.menu.performIdentifierAction(android.R.id.copy, 0)
            assertEquals("Copy plain text.", view.selectedText)
        }
    }

    @Test fun verticalViewportEdgesExtendSelectionInBothDirectionsAndCancelStopsFrames() = withView("One two three four five six seven eight.\n\n".repeat(100)) { activity, view, document ->
        lateinit var scroll: ScrollView
        main {
            (view.parent as? android.view.ViewGroup)?.removeView(view)
            val root = FrameLayout(activity)
            scroll = ScrollView(activity)
            root.addView(scroll, FrameLayout.LayoutParams((200 * screenDensity).toInt(), (180 * screenDensity).toInt()))
            scroll.addView(view, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT))
            activity.setContentView(root)
        }
        instrumentation.waitForIdleSync()
        main {
            call(view, "beginSelectionAtViewPoint", 4 * screenDensity, 8 * screenDensity)
            val start = (field(view, "selectionOverlay") as MarklineSelectionOverlay).currentSnapshot
            assertNotNull(start)
            call(view, "updateSelectionAutoScroll", 100 * screenDensity, 178 * screenDensity)
            assertTrue((field(view, "autoScrollVerticalPixelsPerFrame") as Int) > 0)
            val frame = field(view, "selectionAutoScroll") as Runnable
            repeat(30) { frame.run() }
            assertTrue(scroll.scrollY > 100 * screenDensity)
            val selection = requireNotNull((field(view, "selectionOverlay") as MarklineSelectionOverlay).currentSnapshot)
            assertTrue(selection.sourceEnd > requireNotNull(start).sourceEnd)
            assertTrue(document.param.content.length > selection.sourceEnd)
            val previous = scroll.scrollY
            call(view, "updateSelectionAutoScroll", 100 * screenDensity, scroll.scrollY + screenDensity)
            repeat(10) { frame.run() }
            assertTrue(scroll.scrollY < previous)
            view.cancelSelection()
            val stopped = scroll.scrollY
            frame.run()
            assertEquals(stopped, scroll.scrollY)
            assertEquals(0, field(view, "autoScrollVerticalPixelsPerFrame"))
            assertEquals("", view.selectedText)
        }
    }

    @Test fun nestedScrollParentClampsAtBottomAndReleaseStopsAutoscroll() = withView("A long paragraph for nested scrolling.\n\n".repeat(60)) { activity, view, _ ->
        lateinit var scroll: NestedScrollView
        main {
            (view.parent as? android.view.ViewGroup)?.removeView(view)
            val root = FrameLayout(activity)
            scroll = NestedScrollView(activity)
            root.addView(scroll, FrameLayout.LayoutParams((200 * screenDensity).toInt(), (180 * screenDensity).toInt()))
            scroll.addView(view, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT))
            activity.setContentView(root)
        }
        instrumentation.waitForIdleSync()
        main {
            scroll.scrollTo(0, view.height)
            val bottom = scroll.scrollY
            call(view, "beginSelectionAtViewPoint", 4 * screenDensity, bottom + 8 * screenDensity)
            call(view, "updateSelectionAutoScroll", 100 * screenDensity, bottom + 178 * screenDensity)
            val frame = field(view, "selectionAutoScroll") as Runnable
            frame.run()
            assertEquals(bottom, scroll.scrollY)
            assertEquals(0, field(view, "autoScrollVerticalPixelsPerFrame"))
            view.cancelSelection()
            scroll.scrollTo(0, 0)
            call(view, "beginSelectionAtViewPoint", 4 * screenDensity, 8 * screenDensity)
            call(view, "updateSelectionAutoScroll", 100 * screenDensity, 178 * screenDensity)
            assertTrue((field(view, "autoScrollVerticalPixelsPerFrame") as Int) > 0)
            view.release()
            frame.run()
            assertEquals(0, scroll.scrollY)
            assertEquals(0, field(view, "autoScrollVerticalPixelsPerFrame"))
        }
    }

    @Test fun streamReplacementCancelsSelectionBeforeClosingItsOwnedDocument() = withView("Initial text") { _, view, _ ->
        val first = build("First stream document")
        val second = build("Second stream document")
        main {
            assertTrue(view.applyStreamUpdate(MarklineStreamUpdate(1, MarklineStreamRenderStatus.PUBLISHED, false, first)))
            assertTrue(view.selectAllText())
            var cancellations = 0
            view.setListener(object : MarklineViewListener {
                override fun onEvent(view: MarklineView, event: MarklineEvent): MarklineEventDisposition {
                    if (event is MarklineSelectionEvent && event.phase == MarklineSelectionPhase.CANCEL) {
                        cancellations++
                        assertTrue("old document was closed before its selection cancellation", first.getHeight() > 0)
                    }
                    return MarklineEventDisposition.CONTINUE
                }
            })
            assertTrue(view.applyStreamUpdate(MarklineStreamUpdate(2, MarklineStreamRenderStatus.PUBLISHED, false, second)))
            assertEquals(1, cancellations)
            assertEquals("", view.selectedText)
            view.setListener(null)
        }
    }
}
