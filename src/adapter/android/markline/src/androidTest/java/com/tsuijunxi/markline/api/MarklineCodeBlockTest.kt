//
//  MarklineCodeBlockTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.view.BlockContainerView

import android.app.Activity
import android.app.Application
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.PointF
import android.util.TypedValue
import android.widget.FrameLayout
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

@RunWith(AndroidJUnit4::class)
class MarklineCodeBlockTest {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private val body = "int first = 123456789; // a long line that must scroll beyond the viewport\nint second = first + 42;\n"
    private fun main(block: () -> Unit) = instrumentation.runOnMainSync(block)
    private fun build(style: MarklineStyle = MarklineStyle(), text: String = body, width: Float = 200f): MarklineDocument {
        MarklineEngine.init(instrumentation.targetContext.applicationContext as Application)
        return requireNotNull(MarklineEngine.buildDocument(MarklineParam("```cpp\n" + text + "```",
            MLSize(width, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), layoutStyle = style)))
    }
    private fun withView(style: MarklineStyle, text: String = body, block: (Activity, MarklineView, MarklineDocument) -> Unit) {
        build(style, text).use { document ->
            val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            val activity = instrumentation.startActivitySync(intent)
            lateinit var view: MarklineView
            main {
                val root = FrameLayout(activity)
                view = MarklineView(activity)
                view.mountDocument(document)
                root.addView(view, FrameLayout.LayoutParams((200 * screenDensity).toInt(), FrameLayout.LayoutParams.WRAP_CONTENT))
                activity.setContentView(root)
            }
            instrumentation.waitForIdleSync()
            try { block(activity, view, document) } finally { main { view.release(); activity.finish() }; instrumentation.waitForIdleSync() }
        }
    }
    private fun host(view: MarklineView) = view.getChildAt(0) as BlockContainerView
    private fun clipboard(context: Context) = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
    private fun column(view: BlockContainerView): IntArray {
        val bitmap = Bitmap.createBitmap(view.width, view.height, Bitmap.Config.ARGB_8888)
        view.draw(Canvas(bitmap))
        val width = kotlin.math.floor(view.spec.pinnedLeadingWidth * screenDensity).toInt()
        val top = kotlin.math.ceil(view.spec.headerHeight * screenDensity).toInt()
        val height = view.height - top
        val result = IntArray(width * height)
        bitmap.getPixels(result, 0, width, 0, top, width, height)
        bitmap.recycle()
        return result
    }

    @Test fun softWrapExpandsHeightWithoutChangingCompleteBodyOrDefaultMode() {
        build().use { plain ->
            build(MarklineStyle(wrapsCodeBlockLines = true)).use { wrapped ->
                assertTrue(wrapped.getHeight() > plain.getHeight())
                assertEquals(body, wrapped.getCodeBlocks().single().codeText)
                val host = wrapped.getCodeBlocks().single()
                assertEquals(host.viewportWidth, host.contentWidth, 0.1f)
                assertFalse(host.horizontallyScrollable)
                assertTrue(wrapped.param.layoutStyle!!.wrapsCodeBlockLines)
                assertFalse(plain.param.layoutStyle!!.wrapsCodeBlockLines)
            }
            assertTrue(plain.getCodeBlocks().single().horizontallyScrollable)
        }
        assertFalse(MarklineConfig.snapshot().wrapsCodeBlockLines)
    }

    @Test fun wrappedUnicodeTabsAndBlankRowsRemainSelectableAndCopyable() = withView(
        MarklineStyle(wrapsCodeBlockLines = true, showsCodeBlockCopyButton = true),
        "first 中文 é 👩‍💻 repeated words repeated words\r\n\n   \nsecond\t中文 repeated words\u2028after separator 中文\tend\r\n") { activity, view, document ->
        main {
            assertTrue(document.getHeight() > 50)
            assertTrue(view.selectAllText())
            assertTrue(view.selectedText.contains("first 中文 é 👩‍💻"))
            assertTrue(view.selectedText.contains("second\t中文"))
            assertTrue(view.selectedText.contains("after separator 中文\tend"))
            assertTrue(view.copyCodeBlock(document.getCodeBlocks().single().identifier))
            assertEquals(document.getCodeBlocks().single().codeText, clipboard(activity).primaryClip?.getItemAt(0)?.text.toString())
            assertEquals(0, host(view).scrollView.scrollX)
        }
    }

    @Test fun wrappedStreamingCodeMatchesFreshBuildAfterStablePrefixReuse() {
        MarklineEngine.init(instrumentation.targetContext.applicationContext as Application)
        val style = MarklineStyle(wrapsCodeBlockLines = true)
        val param = MarklineParam("", MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), layoutStyle = style)
        val prefix = "```cpp\nint stable = 123456789; // repeated words repeated words\n```\n\n"
        val done = CountDownLatch(1)
        var failure: Throwable? = null
        val stream = MarklineStream(param)
        try {
            stream.appendChunk(prefix) { first ->
                first.document?.close()
                stream.appendChunk("Later text.") { second ->
                    try {
                        requireNotNull(second.document).use { reused ->
                            requireNotNull(MarklineEngine.buildDocument(param.withContent(prefix + "Later text."))).use { fresh ->
                                assertEquals(fresh.getHeight(), reused.getHeight())
                                assertEquals(fresh.getCodeBlocks().single().codeText, reused.getCodeBlocks().single().codeText)
                                assertEquals(fresh.getCodeBlocks().single().contentWidth, reused.getCodeBlocks().single().contentWidth, 0.1f)
                            }
                        }
                    } catch (error: Throwable) { failure = error } finally { done.countDown() }
                }
            }
            assertTrue(done.await(20, TimeUnit.SECONDS))
            failure?.let { throw it }
        } finally { stream.close() }
    }

    @Test fun indivisibleEmojiRetainsNecessaryOverflowInANarrowViewport() {
        build(MarklineStyle(wrapsCodeBlockLines = true), "👩‍💻\n", width = 24f).use { document ->
            val host = document.getCodeBlocks().single()
            assertTrue(host.contentWidth > host.viewportWidth)
            assertTrue(host.horizontallyScrollable)
            assertEquals("👩‍💻\n", host.codeText)
        }
    }

    @Test fun appearanceUpdateCanRestoreHorizontalScrolling() = withView(MarklineStyle(wrapsCodeBlockLines = true)) { _, view, document ->
        val done = CountDownLatch(1)
        var failure: Throwable? = null
        main {
            view.updateAppearance(document.param.withLayoutStyle(MarklineStyle(wrapsCodeBlockLines = false))) { adopted ->
                try {
                    assertTrue(adopted)
                    val current = MarklineView::class.java.getDeclaredField("document").let { it.isAccessible = true; it.get(view) as MarklineDocument }
                    assertTrue(current.getHeight() < document.getHeight())
                    assertTrue(current.getCodeBlocks().single().horizontallyScrollable)
                } catch (error: Throwable) { failure = error } finally { done.countDown() }
            }
        }
        assertTrue(done.await(20, TimeUnit.SECONDS))
        failure?.let { throw it }
    }

    @Test fun fixedLineNumberPixelsStayStableWhileTheCodeViewportScrolls() = withView(
        MarklineStyle(showsCodeBlockLanguage = true, showsCodeBlockCopyButton = true)) { _, view, document ->
        main {
            val host = host(view)
            assertTrue(host.spec.pinnedLeadingWidth > 0)
            assertEquals(44f, host.spec.headerHeight, 0f)
            assertEquals("cpp", host.spec.codeLanguage)
            val before = column(host)
            assertTrue("fixed column has no line-number ink", before.toSet().size > 1)
            host.scrollView.scrollTo((100 * screenDensity).toInt(), 0)
            assertTrue(host.scrollView.scrollX > 0)
            assertArrayEquals("pinned=${host.spec.pinnedLeadingWidth * screenDensity}, size=${host.width}x${host.height}, header=${host.spec.headerHeight * screenDensity}", before, column(host))
            // Exercise a scroll offset beyond one viewport: clipping is in
            // content coordinates and must leave the visible code body intact.
            host.scrollView.scrollTo(host.scrollView.getChildAt(0).width, 0)
            assertTrue(host.scrollView.scrollX > host.width)
            assertArrayEquals(before, column(host))
            val bitmap = Bitmap.createBitmap(host.width, host.height, Bitmap.Config.ARGB_8888)
            try {
                host.draw(Canvas(bitmap))
                val left = kotlin.math.ceil(host.spec.pinnedLeadingWidth * screenDensity).toInt() + 2
                val top = kotlin.math.ceil(host.spec.headerHeight * screenDensity).toInt() + 2
                var hasCodeInk = false
                for (y in top until host.height - (8 * screenDensity).toInt()) {
                    for (x in left until host.width - 2) {
                        val color = bitmap.getPixel(x, y)
                        if ((color ushr 24) > 0 && android.graphics.Color.red(color) < 180 &&
                            android.graphics.Color.green(color) < 180 && android.graphics.Color.blue(color) < 180) hasCodeInk = true
                    }
                }
                assertTrue("scrolled code body has no visible glyphs", hasCodeInk)
            } finally { bitmap.recycle() }
            assertEquals(body, document.getCodeBlocks().single().codeText)
        }
    }

    @Test fun completeCodeBodyUsesParserIndentationAndLineEndingNormalization() {
        build(text = "\tfirst\r\n").use { assertEquals("    first\n", it.getCodeBlocks().single().codeText) }
    }

    @Test fun completeCopyAndNativeButtonPreserveUnicodeTabsBlankLinesAndTrailingNewline() = withView(
        MarklineStyle(showsCodeBlockLanguage = true, showsCodeBlockCopyButton = true), "let\tname = \"中文\";\n\nreturn name;\n") { activity, view, document ->
        main {
            val block = document.getCodeBlocks().single()
            assertEquals("let\tname = \"中文\";\n\nreturn name;\n", block.codeText)
            assertTrue(view.copyCodeBlock(block.identifier))
            assertEquals(block.codeText, clipboard(activity).primaryClip?.getItemAt(0)?.text.toString())
            assertFalse(view.copyCodeBlock("invalid"))
            assertTrue(requireNotNull(host(view).codeCopyButton).performClick())
            assertEquals(block.codeText, clipboard(activity).primaryClip?.getItemAt(0)?.text.toString())
        }
    }

    @Test fun hiddenNumbersAndNarrowWidthsHaveConsistentMetadata() {
        build().use { base ->
            assertTrue(base.getCodeBlocks().single().pinnedLeadingWidth > 0)
            assertEquals(0f, base.getCodeBlocks().single().headerHeight, 0f)
            build(MarklineStyle(showsCodeBlockLanguage = true, showsCodeBlockCopyButton = true)).use { header ->
                assertEquals(base.getHeight() + 44, header.getHeight())
                assertTrue(header.getCodeBlocks().single().pinnedLeadingWidth > 0)
            }
        }
        build(MarklineStyle(showsCodeBlockLineNumbers = false)).use { assertEquals(0f, it.getCodeBlocks().single().pinnedLeadingWidth, 0f) }
        build(width = 24f).use { assertTrue(it.getCodeBlocks().single().pinnedLeadingWidth in 0.01f..24f); assertTrue(it.getHeight() > 0) }
        assertFalse(MarklineConfig.snapshot().showsCodeBlockLanguage)
        assertFalse(MarklineConfig.snapshot().showsCodeBlockCopyButton)
    }

    @Test fun selectionProjectionSkipsTheFixedColumnAndHeaderAfterScrolling() = withView(
        MarklineStyle(showsCodeBlockCopyButton = true)) { _, view, document ->
        main {
            val host = host(view)
            host.scrollView.scrollTo((80 * screenDensity).toInt(), 0)
            val point = MarklineView::class.java.getDeclaredMethod("documentPointForViewPoint", Float::class.javaPrimitiveType, Float::class.javaPrimitiveType).let {
                it.isAccessible = true
                it.invoke(view, host.x + 1f, host.y + (host.spec.headerHeight + 8f) * screenDensity) as PointF
            }
            assertEquals(host.spec.x + host.spec.pinnedLeadingWidth + host.scrollView.scrollX / screenDensity, point.x, 0.01f)
            val selection = requireNotNull(document.createSelectionEvent(point.x, point.y, point.x, point.y, MarklineSelectionPhase.START))
            assertFalse(selection.selectedText == "1" || selection.selectedText == "2")
            assertEquals(host.spec.identifier, selection.snapshot.startPosition.blockContainerIdentifier)
        }
    }

    @Test fun removedCopyButtonCannotCopyAnOldPublication() = withView(MarklineStyle(showsCodeBlockCopyButton = true)) { activity, view, _ ->
        val next = build(MarklineStyle(showsCodeBlockCopyButton = false), "new publication\n")
        main {
            val oldHost = host(view)
            val oldButton = requireNotNull(oldHost.codeCopyButton)
            assertTrue(view.applyStreamUpdate(MarklineStreamUpdate(1, MarklineStreamRenderStatus.PUBLISHED, false, next)))
            assertNull(oldHost.parent)
            assertNull(host(view).codeCopyButton)
            clipboard(activity).setPrimaryClip(android.content.ClipData.newPlainText(null, "sentinel"))
            oldButton.performClick()
            assertEquals("sentinel", clipboard(activity).primaryClip?.getItemAt(0)?.text.toString())
            assertTrue(view.copyCodeBlock(next.getCodeBlocks().single().identifier))
            assertEquals("new publication\n", clipboard(activity).primaryClip?.getItemAt(0)?.text.toString())
        }
    }
}
