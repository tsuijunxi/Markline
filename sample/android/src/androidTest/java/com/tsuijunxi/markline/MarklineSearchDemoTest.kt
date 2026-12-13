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
import com.tsuijunxi.markline.api.MarklineEngine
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

    private fun withDemo(source: String = testSource(), block: (MarklineSearchActivity, EditText, TextView, MarklineView) -> Unit) {
        val context = instrumentation.targetContext
        MarklineEngine.init(context.applicationContext as Application)
        val activity = instrumentation.startActivitySync(Intent(context, MarklineSearchActivity::class.java)
            .putExtra(MarklineSearchActivity.EXTRA_CONTENT, source).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MarklineSearchActivity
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

    @Test fun returningFromSearchRestoresBodyPixelsWithoutScrolling() = verifyBodyRestoredAfterSearch(false)

    @Test fun returningFromSearchRestoresBigMessagePixelsWithoutScrolling() = verifyBodyRestoredAfterSearch(true)

    private fun verifyBodyRestoredAfterSearch(combinesSamples: Boolean) {
        val context = instrumentation.targetContext
        MarklineEngine.init(context.applicationContext as Application)
        val name = "plists/markline_extended_grammar.plist"
        val count = if (combinesSamples) 1 else context.assets.open(name).use { (com.dd.plist.PropertyListParser.parse(it) as com.dd.plist.NSArray).array.size }
        val activity = instrumentation.startActivitySync(Intent(context, MarklineListActivity::class.java)
            .putExtra("PLIST", name).putExtra("COMBINE_SAMPLES", combinesSamples).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MarklineListActivity
        var child: MarklineSearchActivity? = null
        try {
            lateinit var body: MarklineView
            lateinit var recycler: androidx.recyclerview.widget.RecyclerView
            waitUntil("Gallery did not finish publishing") {
                var ready = false
                onMain {
                    recycler = activity.findViewById(R.id.recycler_view)
                    ready = recycler.adapter?.itemCount == count && recycler.findViewHolderForAdapterPosition(0) != null
                    if (ready) body = recycler.findViewHolderForAdapterPosition(0)!!.itemView.findViewById(R.id.markline_view)
                }
                ready
            }
            fun nextFrames() {
                val done = CountDownLatch(1)
                onMain { body.postOnAnimation { body.postOnAnimation { done.countDown() } } }
                assertTrue(done.await(5, TimeUnit.SECONDS))
            }
            val bounds = android.graphics.Rect()
            var color = 0
            onMain { assertTrue(body.getGlobalVisibleRect(bounds)); color = activity.sampleTheme().foreground }
            fun textPixels(label: String): Int {
                val bitmap = requireNotNull(instrumentation.uiAutomation.takeScreenshot())
                try {
                    java.io.File(context.cacheDir, "return-$label.png").outputStream().use {
                        bitmap.compress(android.graphics.Bitmap.CompressFormat.PNG, 100, it)
                    }
                    var found = 0
                    for (y in bounds.top until minOf(bounds.bottom, bitmap.height)) for (x in bounds.left until minOf(bounds.right, bitmap.width)) {
                        val pixel = bitmap.getPixel(x, y)
                        if (kotlin.math.abs(android.graphics.Color.red(pixel) - android.graphics.Color.red(color)) < 20 &&
                            kotlin.math.abs(android.graphics.Color.green(pixel) - android.graphics.Color.green(color)) < 20 &&
                            kotlin.math.abs(android.graphics.Color.blue(pixel) - android.graphics.Color.blue(color)) < 20) ++found
                    }
                    return found
                } finally { bitmap.recycle() }
            }
            nextFrames()
            val baseline = textPixels("baseline")
            assertTrue("Baseline must contain visible rendered text", baseline > 100)
            repeat(2) {
                onMain { activity.findViewById<View>(R.id.open_search).performClick() }
                waitUntil("Search Activity did not open") {
                    onMain {
                        child = androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry.getInstance()
                            .getActivitiesInStage(androidx.test.runner.lifecycle.Stage.RESUMED).filterIsInstance<MarklineSearchActivity>().firstOrNull()
                    }
                    child != null
                }
                onMain { assertEquals(name, child!!.intent.getStringExtra(MarklineSearchActivity.EXTRA_PLIST)) }
                val closing = child!!
                onMain { closing.finish(); child = null }
                waitUntil("Search window did not finish closing") {
                    var closed = false; onMain { closed = closing.isDestroyed }; closed
                }
                waitUntil("Gallery window did not regain focus") {
                    var focused = false; onMain { focused = activity.hasWindowFocus() }; focused
                }
                nextFrames()
                val returned = textPixels("after-$it")
                assertTrue("Returning must restore body pixels before any scroll: baseline=$baseline returned=$returned", returned >= baseline * 0.8)
                onMain { assertEquals(0, recycler.computeVerticalScrollOffset()) }
            }
        } finally { onMain { child?.finish(); activity.finish() } }
    }

    @Test fun searchUsesCurrentContentInsteadOfTheFixedDemo() = withDemo("# 当前页面\n\n当前文章独有关键词。") { _, input, status, view ->
        onMain { input.setText("独有关键词") }
        awaitMatches(status, view, 1)
        onMain { input.setText("Guide") }
        awaitMatches(status, view, 0)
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

    private fun testSource(): String = """
        # Markline 文档

        共享排版内核负责字形、换行与基线，平台负责画布和原生控件。

        阅读 **排版原理** 与 [Guide](https://example.com/source-only "metadata-only")。

        Guide 记录构建参数、布局结果和文档生命周期。

        ## 多语言

        Straße 与 STRASSE；组合重音 é；中文和 العربية 123。

        ## 阶段

        | 内容 | 参考 |
        | --- | --- |
        | 字体与换行 | Guide |
        | 片段与索引 | 排版结果 |

        ## 代码

        ```kotlin
        val title = "Guide"
        val paragraph = "排版"
        ```

        文档发布后，绘制和交互使用同一版排版结果。
    """.trimIndent()
}
