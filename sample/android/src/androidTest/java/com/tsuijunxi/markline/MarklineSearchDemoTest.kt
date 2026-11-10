//
//  MarklineSearchDemoTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.app.Application
import android.content.Intent
import android.view.View
import android.widget.CheckBox
import android.widget.EditText
import android.widget.TextView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineInitializer
import com.tsuijunxi.markline.api.MarklineView
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.CountDownLatch
import java.util.concurrent.ExecutorService
import java.util.concurrent.TimeUnit

@RunWith(AndroidJUnit4::class)
class MarklineSearchDemoTest {
    private val instrumentation = InstrumentationRegistry.getInstrumentation()

    private fun onMain(block: () -> Unit) {
        var failure: Throwable? = null
        instrumentation.runOnMainSync { try { block() } catch (error: Throwable) { failure = error } }
        failure?.let { throw it }
    }

    private fun waitUntil(message: String, condition: () -> Boolean) {
        val deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(15)
        while (System.nanoTime() < deadline) {
            if (condition()) return
            Thread.sleep(25)
        }
        fail(message)
    }

    private fun withDemo(block: (MarklineSearchActivity, EditText, TextView, MarklineView) -> Unit) {
        val context = instrumentation.targetContext
        MarklineInitializer.init(context.applicationContext as Application)
        val activity = instrumentation.startActivitySync(Intent(context, MarklineSearchActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MarklineSearchActivity
        val decor = activity.window.decorView
        lateinit var input: EditText
        lateinit var status: TextView
        lateinit var view: MarklineView
        try {
            onMain {
                input = decor.findViewWithTag("search-query")
                status = decor.findViewWithTag("search-status")
            }
            waitUntil("Search demo did not finish building") {
                var ready = false
                onMain { ready = status.text.toString() == "0 处匹配" }
                ready
            }
            val field = MarklineSearchActivity::class.java.getDeclaredField("marklineView").apply { isAccessible = true }
            onMain { view = field.get(activity) as MarklineView }
            block(activity, input, status, view)
        } finally {
            onMain { activity.finish() }
        }
    }

    private fun awaitMatches(status: TextView, view: MarklineView, count: Int) {
        waitUntil("Expected $count adopted matches") {
            var ready = false
            onMain { ready = status.text.toString() == "$count 处匹配" && view.searchMatches.size == count }
            ready
        }
    }

    @Test fun backgroundSearchHighlightsRenderedTextAndExcludesMetadata() = withDemo { activity, input, status, view ->
        onMain { input.setText("Guide") }
        awaitMatches(status, view, 4)
        onMain {
            assertTrue(view.searchMatches.all { it.selectedText == "Guide" })
            assertEquals(0, view.activeSearchResultIndex)
            input.setText("source-only")
        }
        awaitMatches(status, view, 0)
        onMain { input.setText("排版") }
        awaitMatches(status, view, 5)
        onMain { activity.window.decorView.findViewWithTag<View>("search-clear").performClick() }
        awaitMatches(status, view, 0)
        onMain { assertEquals("", input.text.toString()); assertEquals(-1, view.activeSearchResultIndex) }
    }

    @Test fun caseSensitivityAndRapidQueryChangesUseLatestInput() = withDemo { activity, input, status, view ->
        onMain { input.setText("strasse") }
        awaitMatches(status, view, 2)
        val caseField = MarklineSearchActivity::class.java.getDeclaredField("caseSensitive").apply { isAccessible = true }
        onMain { (caseField.get(activity) as CheckBox).isChecked = true }
        awaitMatches(status, view, 0)
        onMain {
            input.setText("Guide")
            input.setText("source-only")
            input.setText("STRASSE")
        }
        awaitMatches(status, view, 1)
        onMain { assertEquals("STRASSE", view.searchMatches.single().selectedText) }
    }

    @Test fun completedOldQueryCannotOverwriteNewInput() = withDemo { activity, input, status, view ->
        val workerField = MarklineSearchActivity::class.java.getDeclaredField("worker").apply { isAccessible = true }
        val worker = workerField.get(activity) as ExecutorService
        val search = MarklineSearchActivity::class.java.getDeclaredMethod("searchDocument").apply { isAccessible = true }
        onMain {
            input.setText("Guide")
            search.invoke(activity)
            // Finish the worker query while its UI callback is still queued.
            worker.submit {}.get(5, TimeUnit.SECONDS)
            input.setText("source-only")
        }
        onMain { assertTrue(view.searchMatches.isEmpty()) }
        awaitMatches(status, view, 0)
    }

    @Test fun closingWithPendingSearchReleasesDocumentAfterWorkerFinishes() = withDemo { activity, input, _, _ ->
        val workerField = MarklineSearchActivity::class.java.getDeclaredField("worker").apply { isAccessible = true }
        val documentField = MarklineSearchActivity::class.java.getDeclaredField("document").apply { isAccessible = true }
        val worker = workerField.get(activity) as ExecutorService
        val document = documentField.get(activity) as MarklineDocument
        val entered = CountDownLatch(1)
        val release = CountDownLatch(1)
        worker.submit { entered.countDown(); release.await(10, TimeUnit.SECONDS) }
        assertTrue(entered.await(5, TimeUnit.SECONDS))
        try {
            onMain { input.setText("Guide") }
            Thread.sleep(300)
            onMain { activity.finish() }
            instrumentation.waitForIdleSync()
        } finally {
            release.countDown()
        }
        assertTrue(worker.awaitTermination(10, TimeUnit.SECONDS))
        assertEquals(0L, document.getDocumentGeneration())
    }
}
