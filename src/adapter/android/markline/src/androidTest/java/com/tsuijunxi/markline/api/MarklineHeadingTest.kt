//
//  MarklineHeadingTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.content.Intent
import android.util.TypedValue
import android.view.View
import android.widget.FrameLayout
import android.widget.ScrollView
import androidx.core.widget.NestedScrollView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

@RunWith(AndroidJUnit4::class)
class MarklineHeadingTest {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private fun main(block: () -> Unit) {
        var failure: Throwable? = null
        instrumentation.runOnMainSync { try { block() } catch (error: Throwable) { failure = error } }
        failure?.let { throw it }
    }
    private fun build(source: String, width: Float = 200f): MarklineDocument {
        MarklineInitializer.init(instrumentation.targetContext.applicationContext as Application)
        return requireNotNull(MarklineEngine.buildDocument(MarklineParam(source,
            MLSize(width, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))))
    }

    @Test fun streamedOutlineMatchesFullBuildWithoutMutatingThePreviousDocument() {
        MarklineInitializer.init(instrumentation.targetContext.applicationContext as Application)
        val prefix = "# Stable\n\n## Tail"
        val suffix = " grows\n\n## Stable"
        val stream = MarklineStream(MarklineParam("", MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        var first: MarklineDocument? = null
        var next: MarklineDocument? = null
        try {
            val initial = CountDownLatch(1)
            stream.appendChunk(prefix) { first = it.document; initial.countDown() }
            assertTrue(initial.await(10, TimeUnit.SECONDS))
            assertEquals(listOf("stable", "tail"), requireNotNull(first).getHeadings().map { it.identifier })
            val appended = CountDownLatch(1)
            stream.appendChunk(suffix) { next = it.document; appended.countDown() }
            assertTrue(appended.await(10, TimeUnit.SECONDS))
            build(prefix + suffix).use { full ->
                assertEquals(full.getHeadings(), requireNotNull(next).getHeadings())
                assertEquals(listOf("stable", "tail-grows", "stable-1"), full.getHeadings().map { it.identifier })
            }
            assertEquals(listOf("stable", "tail"), requireNotNull(first).getHeadings().map { it.identifier })
        } finally { stream.close(); first?.close(); next?.close() }
    }

    @Test fun outlineUsesDecodedLogicalTextAndOriginalUTF8Ranges() {
        val source = "前文\n\n# **快速**开始 &amp; `API` [指南](https://example.com)\n\n## שלום עולם\n\nSetext title\n---\n\n```md\n# Not a heading\n```"
        build(source).use { document ->
            val headings = document.getHeadings()
            assertEquals(3, headings.size)
            assertEquals("快速开始 & API 指南", headings[0].title)
            assertEquals("快速开始-api-指南", headings[0].identifier)
            assertEquals(listOf(1, 2, 2), headings.map { it.level })
            assertEquals("שלום עולם", headings[1].title)
            assertEquals("Setext title", headings[2].title)
            assertEquals(source.substringBefore("快速").toByteArray(Charsets.UTF_8).size, headings[0].sourceStart)
            assertTrue(headings[0].sourceEnd > headings[0].sourceStart)
            assertTrue(headings[0].height > 0)
            assertTrue(headings[1].y > headings[0].y)
        }
        build("# ![Diagram](https://example.com/outline.png) title").use {
            assertEquals("Diagram title", it.getHeadings().single().title)
            assertEquals("diagram-title", it.getHeadings().single().identifier)
        }
    }

    @Test fun duplicatesNaturalSuffixesAndCanonicalUnicodeStayUnique() {
        build("# API\n\n# API\n\n# API-1\n\n# API\n\n# !!!\n\n# é\n\n# é").use {
            assertEquals(listOf("api", "api-1", "api-1-1", "api-2", "section", "é", "é-1"), it.getHeadings().map { heading -> heading.identifier })
        }
    }

    @Test fun nestedHeadingGeometryChangesWithWidthButIdentifiersDoNot() {
        val source = "> ## A long nested heading that wraps across multiple lines\n\n> Content\n\n### Final"
        build(source, 100f).use { narrow -> build(source, 400f).use { wide ->
            assertEquals(2, narrow.getHeadings().size)
            assertEquals(narrow.getHeadings().map { it.identifier }, wide.getHeadings().map { it.identifier })
            assertTrue(narrow.getHeadings().first().x > 0)
            assertTrue(narrow.getHeadings().first().height > wide.getHeadings().first().height)
        } }
    }

    @Test fun scrollAndNestedScrollResolveEncodedAnchorsFromDifferentStartingOffsets() {
        val source = "# Top\n\n" + "A paragraph before the destination.\n\n".repeat(30) + "## 中文终点\n\nEnd."
        build(source).use { document ->
            val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            val activity = instrumentation.startActivitySync(intent)
            try {
                for (nested in listOf(false, true)) {
                    lateinit var view: MarklineView
                    lateinit var scroll: FrameLayout
                    main {
                        scroll = if (nested) NestedScrollView(activity) else ScrollView(activity)
                        scroll.setPadding(0, 12, 0, 18)
                        val wrapper = FrameLayout(activity)
                        view = MarklineView(activity); view.bindMarklineDocument(document)
                        wrapper.addView(view, FrameLayout.LayoutParams((200 * screenDensity).toInt(), document.getHeight().times(screenDensity).toInt()).apply { topMargin = 40 })
                        scroll.addView(wrapper, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT))
                        activity.setContentView(scroll)
                    }
                    instrumentation.waitForIdleSync()
                    main {
                        assertTrue(view.scrollToAnchor("#%E4%B8%AD%E6%96%87%E7%BB%88%E7%82%B9", false))
                        val maximum = scroll.getChildAt(0).height - scroll.height + scroll.paddingTop + scroll.paddingBottom
                        assertEquals(maximum, scroll.scrollY)
                        assertFalse(view.scrollToAnchor("#missing", false))
                        assertTrue(view.scrollToAnchor("top", false))
                        val y = 40 + (document.getHeadings().first().y * screenDensity).toInt()
                        assertEquals(y, scroll.scrollY)
                        assertTrue(view.scrollToAnchor("#中文终点", false))
                        assertEquals(maximum, scroll.scrollY)
                        assertTrue(view.selectAllText())
                        build("# Replacement").use { replacement ->
                            var replaced = false
                            view.setListener(object : MarklineViewListener {
                                override fun onEvent(view: MarklineView, event: MarklineEvent): MarklineEventDisposition {
                                    if (!replaced && event is MarklineSelectionEvent && event.phase == MarklineSelectionPhase.CANCEL) {
                                        replaced = true
                                        view.bindMarklineDocument(replacement)
                                    }
                                    return MarklineEventDisposition.CONTINUE
                                }
                            })
                            assertFalse(view.scrollToAnchor("top", false))
                            assertTrue(replaced)
                        }
                        view.release()
                    }
                }
            } finally { main { activity.finish() } }
        }
    }

    @Test fun closedEmptyAndReplacedDocumentsDoNotExposeStaleHeadings() {
        build("plain").use { assertTrue(it.getHeadings().isEmpty()) }
        val closed = build("# Closed"); closed.close(); assertTrue(closed.getHeadings().isEmpty())
        build("# Removed").use { first -> build("## Current").use { next -> main {
            val view = MarklineView(instrumentation.targetContext)
            view.bindMarklineDocument(first)
            assertFalse(view.scrollToAnchor("removed", false))
            view.bindMarklineDocument(next)
            assertFalse(view.scrollToAnchor("removed", false))
            assertEquals("current", next.getHeadings().single().identifier)
            assertEquals("removed", first.getHeadings().single().identifier)
            view.release()
        } } }
    }
}
