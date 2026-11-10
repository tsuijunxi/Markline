//
//  MarklineConcurrentBuildTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.graphic.Font
import com.tsuijunxi.markline.native_.graphic.TextLayout
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.util.Collections
import java.util.concurrent.Callable
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit

@RunWith(AndroidJUnit4::class)
class MarklineConcurrentBuildTest {
    @Test
    fun textMeasurementKeepsFontStateIsolatedAcrossThreads() {
        val fonts = listOf("serif", "sans-serif", "monospace").flatMap { family ->
            listOf(12f, 18f, 26f, 40f).flatMap { size -> listOf(1, 2, 4).map { style -> Font.create(family, style, size) } }
        }
        val text = "1. Mixed 中文 שלום العربية"
        fun bounds(index: Int): List<Float> {
            val value = TextLayout.getBounds(text, fonts[index])
            return listOf(value.x, value.y, value.w, value.h)
        }
        val expected = fonts.indices.map(::bounds)
        val executor = Executors.newFixedThreadPool(8)
        val ready = CountDownLatch(8)
        val start = CountDownLatch(1)
        try {
            val futures = (0 until 8).map { worker -> executor.submit(Callable {
                ready.countDown()
                check(start.await(15, TimeUnit.SECONDS))
                repeat(200) { iteration ->
                    val index = (worker * 7 + iteration) % fonts.size
                    assertEquals("worker=$worker iteration=$iteration font=$index", expected[index], bounds(index))
                }
            }) }
            assertTrue(ready.await(15, TimeUnit.SECONDS))
            start.countDown()
            futures.forEach { it.get(30, TimeUnit.SECONDS) }
        } finally {
            start.countDown()
            executor.shutdownNow()
            assertTrue(executor.awaitTermination(30, TimeUnit.SECONDS))
        }
    }

    private data class DocumentResult(val width: Int, val height: Int, val text: String?, val accessibility: List<String>)

    private fun source(worker: Int, iteration: Int): String {
        val samples = listOf(
            "# 中文\n\n**bold** &amp; [link](https://example.com).",
            "שלום 123 العربية 👩‍💻 e\u0301",
            "- [x] done\n- [ ] pending\n  - nested\n\n1. first\n2. second",
            "| Name | Value |\n| --- | ---: |\n| 中文 | שלום |",
            "```cpp\nint main() { return 42; }\n```",
            "> quote **bold**\n\nH<sub>2</sub>O and <u>underline</u>."
        )
        return "job-$worker-$iteration\n\n${samples[(worker + iteration) % samples.size]}"
    }

    private fun param(worker: Int, iteration: Int) = MarklineParam(
        source(worker, iteration), MLSize(180f + worker * 37f, TypedValue.COMPLEX_UNIT_DIP),
        MLSize(13f + worker, TypedValue.COMPLEX_UNIT_DIP)
    )

    private fun snapshot(document: MarklineDocument) = DocumentResult(
        document.getWidth(), document.getHeight(), document.getRawContent(),
        document.getAccessibilityNodes().map {
            "${it.role}:${it.x},${it.y},${it.width},${it.height}:${it.sourceStart},${it.sourceEnd}:${it.label}:${it.url}:${it.children}:${it.actions}"
        }
    )

    @Test
    fun independentBackgroundBuildsMatchSerialGeometryAndReleaseTheirHandles() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val workerCount = 6
        val iterations = 12
        val executor = Executors.newFixedThreadPool(workerCount)
        val ready = CountDownLatch(workerCount)
        val start = CountDownLatch(1)
        val generations = Collections.synchronizedSet(mutableSetOf<Long>())
        try {
            val expected = (0 until workerCount).map { worker ->
                (0 until iterations).map { iteration ->
                    val document = MarklineEngine.buildDocument(param(worker, iteration))
                    assertNotNull(document)
                    try { snapshot(document!!) } finally { document?.close() }
                }
            }
            val before = MarklineEngine.nativeHandleTelemetry()
            val futures = (0 until workerCount).map { worker ->
                executor.submit(Callable {
                    ready.countDown()
                    check(start.await(15, TimeUnit.SECONDS)) { "Worker missed start barrier" }
                    repeat(iterations) { iteration ->
                        assertTrue(MarklineEngine.canParse(source(worker, iteration)))
                        val document = MarklineEngine.buildDocument(param(worker, iteration))
                        assertNotNull(document)
                        try {
                            assertEquals("worker=$worker iteration=$iteration", expected[worker][iteration], snapshot(document!!))
                            val generation = document.getDocumentGeneration()
                            assertTrue(generation > 0L)
                            assertTrue("Duplicate document generation", generations.add(generation))
                        } finally {
                            document?.close()
                        }
                    }
                    iterations
                })
            }
            assertTrue("Workers did not reach start barrier", ready.await(15, TimeUnit.SECONDS))
            start.countDown()
            assertEquals(workerCount * iterations, futures.map { it.get(60, TimeUnit.SECONDS) }.sum())
            val after = MarklineEngine.nativeHandleTelemetry()
            assertEquals(before.builder.live, after.builder.live)
            assertEquals(before.document.live, after.document.live)
            assertEquals(before.customGenerator.live, after.customGenerator.live)
            assertEquals(before.stream.live, after.stream.live)
        } finally {
            start.countDown()
            executor.shutdownNow()
            val terminated = executor.awaitTermination(60, TimeUnit.SECONDS)
            if (terminated) MarklineEngine.release()
            assertTrue("Build workers did not terminate", terminated)
        }
    }
}
