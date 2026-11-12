//
//  MarklineStreamTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.content.Context
import android.util.TypedValue
import android.view.View
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.plugin.ICustomViewGenerator
import com.tsuijunxi.markline.native_.utils.IView
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.text.BreakIterator
import java.util.Locale
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicInteger

@RunWith(AndroidJUnit4::class)
class MarklineStreamTest {
    @Test
    fun unchangedPresentationRetainsOnlyItsPublishedCustomViews() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        val creations = AtomicInteger()
        fun awaitDocument(submit: (((MarklineStreamUpdate) -> Unit)) -> Unit): MarklineDocument {
            val done = CountDownLatch(1)
            var result: MarklineStreamUpdate? = null
            submit { result = it; done.countDown() }
            assertTrue(done.await(10, TimeUnit.SECONDS))
            assertTrue(requireNotNull(result).published)
            return requireNotNull(result?.document)
        }
        try {
            stream.registerViewGenerator("publication-widget", object : ICustomViewGenerator {
                override fun createView(name: String, attribute: Map<String, String>): IView {
                    creations.incrementAndGet()
                    return StreamTestCustomView()
                }
                override fun layoutView(name: String, attribute: Map<String, String>): FloatArray = floatArrayOf(20f, 10f, 0f)
            })
            val first = awaitDocument { stream.appendChunk("Before <publication-widget /> after.\n\nPending", it) }
            val owner = first.getCustomViewList().single()
            val created = creations.get()
            first.close()
            val next = awaitDocument { stream.appendChunk(" grows", it) }
            try {
                assertEquals(created, creations.get())
                assertTrue(next.hasHostDefinedCustomViews())
                assertTrue(next.getCustomViewList().single() === owner)
            } finally { next.close() }
            awaitDocument { stream.replaceContent("# Plain\n\nPending", it) }.use {
                assertTrue(it.getCustomViewList().isEmpty())
                assertTrue(!it.hasHostDefinedCustomViews())
            }
        } finally { stream.close() }
    }

    @Test
    fun supersededMainThreadDeliveryStillCompletesWithStaleStatus() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        val done = CountDownLatch(1)
        var result: MarklineStreamUpdate? = null
        val completion: (MarklineStreamUpdate) -> Unit = { result = it; done.countDown() }
        try {
            val deliver = MarklineStream::class.java.getDeclaredMethod("deliver", MarklineStreamUpdate::class.java, kotlin.Function1::class.java)
            deliver.isAccessible = true
            deliver.invoke(stream, MarklineStreamUpdate(Long.MAX_VALUE, MarklineStreamRenderStatus.PUBLISHED, false, null), completion)
            assertTrue(done.await(10, TimeUnit.SECONDS))
            assertEquals(MarklineStreamRenderStatus.STALE, requireNotNull(result).status)
            assertEquals(null, result?.document)
        } finally { stream.close() }
    }

    @Test
    fun pendingPresentationSurvivesNativeRebuildAndFinishReleasesLiteralText() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        fun awaitUpdate(submit: (((MarklineStreamUpdate) -> Unit)) -> Unit): MarklineStreamUpdate {
            val done = CountDownLatch(1)
            var result: MarklineStreamUpdate? = null
            submit { result = it; done.countDown() }
            assertTrue(done.await(10, TimeUnit.SECONDS))
            return requireNotNull(result).also { assertTrue(it.published) }
        }
        try {
            val source = "# Visible\n\nPending ![image](https://example.com/a"
            val first = requireNotNull(awaitUpdate { stream.appendChunk(source, it) }.document)
            try {
                assertTrue(first.presentationSourceEnd() >= 0L)
                assertEquals(first.presentationSourceEnd(), first.param.presentationSourceEnd)
                assertTrue(first.findText("Pending").isEmpty())
                val rebuilt = requireNotNull(MarklineEngine.buildDocument(first.param.withMaxWidth(MLSize(220f, TypedValue.COMPLEX_UNIT_DIP))))
                try {
                    assertEquals(source, rebuilt.sourceContent())
                    assertEquals(first.presentationSourceEnd(), rebuilt.presentationSourceEnd())
                    assertTrue(rebuilt.findText("Pending").isEmpty())
                } finally { rebuilt.close() }
            } finally { first.close() }
            val final = requireNotNull(awaitUpdate { stream.finish(it) }.document)
            try {
                assertEquals(-1L, final.presentationSourceEnd())
                assertTrue(final.findText("Pending").isNotEmpty())
            } finally { final.close() }
        } finally { stream.close() }
    }

    @Test
    fun publishedParametersUseTheBuiltSourceWhenAppendArrivesDuringLayout() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val sources = java.util.Collections.synchronizedList(mutableListOf<String>())
        val wrapped = CountDownLatch(2)
        val firstDelivered = CountDownLatch(1)
        val param = MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
        val stream = MarklineStream(param)
        val layoutCalls = AtomicInteger()
        val initial = "before <source-probe /> after\n\n"
        try {
            stream.registerViewGenerator("source-probe", object : ICustomViewGenerator {
                override fun createView(name: String, attribute: Map<String, String>): IView = StreamTestCustomView()
                override fun layoutView(name: String, attribute: Map<String, String>): FloatArray {
                    if (layoutCalls.incrementAndGet() == 1) {
                        stream.appendChunk(" later") {
                            sources.add(it.document?.param?.content.orEmpty())
                            it.document?.close()
                            wrapped.countDown()
                        }
                    } else {
                        check(firstDelivered.await(10, TimeUnit.SECONDS))
                    }
                    return floatArrayOf(20f, 10f, 0f)
                }
            })
            stream.appendChunk(initial) {
                sources.add(it.document?.param?.content.orEmpty())
                it.document?.close()
                firstDelivered.countDown()
                wrapped.countDown()
            }
            assertTrue(wrapped.await(15, TimeUnit.SECONDS))
            assertEquals(listOf(initial, initial + " later"), sources.toList())
        } finally {
            firstDelivered.countDown()
            stream.close()
        }
    }

    @Test
    fun generatorRegistrationIsFrozenWhenTheFirstRequestStarts() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        try {
            stream.appendChunk("Started") { it.document?.close() }
            var rejected = false
            try {
                stream.registerViewGenerator("late-widget", object : ICustomViewGenerator {
                    override fun createView(name: String, attribute: Map<String, String>): IView = StreamTestCustomView()
                    override fun layoutView(name: String, attribute: Map<String, String>): FloatArray = floatArrayOf(20f, 10f, 0f)
                })
            } catch (_: IllegalStateException) {
                rejected = true
            }
            assertTrue(rejected)
        } finally {
            stream.close()
        }
    }

    @Test
    fun stableParagraphProjectionIsSharedAndFinishDoesNotRegenerateGlyphs() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        fun awaitUpdate(submit: (((MarklineStreamUpdate) -> Unit)) -> Unit): MarklineStreamUpdate {
            val done = CountDownLatch(1)
            var result: MarklineStreamUpdate? = null
            submit { result = it; done.countDown() }
            assertTrue(done.await(10, TimeUnit.SECONDS))
            val update = requireNotNull(result)
            assertTrue(update.published)
            return update
        }
        try {
            awaitUpdate { completion -> stream.appendChunk("Stable **paragraph**.\n\nSecond stable paragraph.\n\nTail", completion) }.document?.close()
            val next = awaitUpdate { completion -> stream.appendChunk(" grows\n\n", completion) }
            next.document.use {
                val metrics = requireNotNull(next.profile).buildMetrics
                assertEquals(1L, metrics.getValue("reusedParagraphCount"))
                assertEquals(2L, metrics.getValue("paragraphCount"))
                assertTrue(metrics.getValue("reusedGlyphCount") > 0)
                assertEquals(0L, metrics.getValue("copiedCommandCount"))
                assertEquals(0L, metrics.getValue("blockContainerCount"))
            }
            val final = awaitUpdate { completion -> stream.finish(completion) }
            final.document.use {
                val completed = requireNotNull(final.profile).buildMetrics
                assertEquals(0L, completed.getValue("paragraphCount"))
                assertEquals(0L, completed.getValue("glyphCount"))
                assertEquals(3L, completed.getValue("reusedParagraphCount"))
            }
        } finally { stream.close() }
    }

    @Test
    fun renderObjectReuseCanBeDisabledWithoutDisablingIncrementalParsing() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)), renderObjectReuseEnabled = false)
        try {
            val first = CountDownLatch(1)
            stream.appendChunk("Stable paragraph.\n\nTail") {
                it.document?.close()
                first.countDown()
            }
            assertTrue(first.await(10, TimeUnit.SECONDS))
            val second = CountDownLatch(1)
            var profile: MarklineStreamProfile? = null
            stream.appendChunk(" grows\n\n") {
                profile = it.profile
                it.document?.close()
                second.countDown()
            }
            assertTrue(second.await(10, TimeUnit.SECONDS))
            val measured = requireNotNull(profile)
            assertEquals(false, measured.renderObjectReuseEnabled)
            assertEquals(MarklineStreamParseMode.INCREMENTAL, measured.parseMode)
            assertEquals(1L, measured.reusedAstBlockCount)
            assertEquals(0L, measured.reusedRenderObjectBlockCount)
            assertEquals(0.0, measured.reuseCheckDurationMillis, 0.0)
            assertEquals(0.0, measured.cloneDurationMillis, 0.0)
            assertTrue(measured.parserDurationMillis > 0.0)
            assertTrue(measured.astCloneDurationMillis > 0.0)
            assertTrue(measured.snapshotDurationMillis > 0.0)
            assertTrue(measured.baselineCommitDurationMillis > 0.0)
            assertTrue(measured.buildMetrics.getValue("paragraphCount") > 0L)
            assertTrue(measured.buildMetrics.getValue("fragmentCount") > 0L)
            assertTrue(measured.buildMetrics.getValue("commandCount") > 0L)
            assertTrue(measured.buildMetrics.getValue("paragraphProjectionNanoseconds") > 0L)
            assertTrue(measured.buildMetrics.values.all { it >= 0L })
            assertEquals(measured.prepareDurationMillis + measured.baselineCommitDurationMillis, measured.totalDurationMillis, 0.000001)
        } finally {
            stream.close()
        }
    }

    @Test
    fun publicationWithoutCompletionReleasesItsDocument() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val baseline = MarklineEngine.nativeHandleTelemetry().document.live
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))

        stream.appendChunk("a completed paragraph\n\n")
        val completion = CountDownLatch(1)
        var finalUpdate: MarklineStreamUpdate? = null
        stream.finish {
            finalUpdate = it
            completion.countDown()
        }
        assertTrue(completion.await(5, TimeUnit.SECONDS))
        finalUpdate?.document?.close()
        stream.close()
        assertEquals(baseline, MarklineEngine.nativeHandleTelemetry().document.live)
    }

    @Test
    fun appendPublishesLatestSnapshotAndFinishClosesSession() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        val published = CountDownLatch(1)
        var documentGeneration = 0L

        stream.appendChunk("# Stream\n\n")
        val expectedRevision = stream.appendChunk("Hello **world**") { update ->
            if (update.published) {
                documentGeneration = update.document?.getDocumentGeneration() ?: 0L
                published.countDown()
            }
        }
        assertTrue(published.await(10, TimeUnit.SECONDS))
        assertEquals(expectedRevision, stream.revision)
        assertEquals("# Stream\n\nHello **world**", stream.content)
        assertNotEquals(0L, documentGeneration)

        val finished = CountDownLatch(1)
        stream.finish { update ->
            if (update.published && update.final) finished.countDown()
        }
        assertTrue(finished.await(10, TimeUnit.SECONDS))
        assertTrue(stream.isClosed)

        val rejected = CountDownLatch(1)
        assertEquals(0L, stream.appendChunk("ignored") { update ->
            if (update.status == MarklineStreamRenderStatus.CLOSED) rejected.countDown()
        })
        assertTrue(rejected.await(2, TimeUnit.SECONDS))
        stream.close()
        assertEquals(0L, MarklineEngine.nativeHandleTelemetry().stream.live)
    }

    @Test
    fun allRequestsAfterCloseReturnClosedWithoutRevivingTheNativeSession() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val baseline = MarklineEngine.nativeHandleTelemetry().stream.live
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        stream.close()

        val callbacks = CountDownLatch(3)
        val statuses = mutableListOf<MarklineStreamRenderStatus>()
        val completion: (MarklineStreamUpdate) -> Unit = {
            synchronized(statuses) { statuses.add(it.status) }
            callbacks.countDown()
        }
        assertEquals(0L, stream.appendChunk("ignored", completion))
        assertEquals(0L, stream.replaceContent("ignored", completion))
        assertEquals(0L, stream.finish(completion))

        assertTrue(callbacks.await(2, TimeUnit.SECONDS))
        assertEquals(listOf(MarklineStreamRenderStatus.CLOSED, MarklineStreamRenderStatus.CLOSED, MarklineStreamRenderStatus.CLOSED), statuses)
        assertEquals(0L, stream.revision)
        assertEquals("", stream.content)
        assertTrue(stream.isClosed)
        assertEquals(baseline, MarklineEngine.nativeHandleTelemetry().stream.live)
    }

    @Test
    fun emptyReplacementPublishesAndClearsThePreviousDocument() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        val initial = CountDownLatch(1)
        stream.replaceContent("Visible content") { update ->
            update.document?.close()
            if (update.published) initial.countDown()
        }
        assertTrue(initial.await(10, TimeUnit.SECONDS))

        val cleared = CountDownLatch(1)
        var emptyUpdate: MarklineStreamUpdate? = null
        stream.replaceContent("") { update ->
            emptyUpdate = update
            cleared.countDown()
        }
        assertTrue(cleared.await(10, TimeUnit.SECONDS))
        assertTrue(emptyUpdate?.published == true)
        assertEquals(0L, emptyUpdate?.profile?.blockCount)
        assertEquals(0, emptyUpdate?.document?.getHeight())
        emptyUpdate?.document?.close()
        stream.close()
    }

    @Test
    fun longMarkdownPublishesEveryIntermediateRevision() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        val source = """
            # Streaming regression

            A paragraph with **bold**, *italic*, ~~deleted~~, `inline code`, [a link](https://example.com), H<sub>2</sub>O and x<sup>2</sup>.

            > A quote with punctuation, a hard break,  
            > and a second line.

            - [x] completed task
            - [ ] pending task
            - nested text with an ![image](https://example.com/image.png)

            | Feature | State | Notes |
            | :--- | :---: | ---: |
            | Parser | Ready | mutable tail |
            | Layout | Ready | stable block reuse |
            | Publish | Ready | atomic snapshot |

            ```cpp
            for (const auto& chunk : stream) {
                document.append(chunk);
            }
            ```

            ## Final section

            The final paragraph keeps growing until the stream is closed, including 中文、emoji 😀 and a trailing escape \\*.
        """.trimIndent()

        chunksForSource(source, 24).forEachIndexed { index, chunk ->
            val completed = CountDownLatch(1)
            var update: MarklineStreamUpdate? = null
            stream.appendChunk(chunk) { value ->
                update = value
                completed.countDown()
            }
            assertTrue("revision ${index + 1} timed out", completed.await(10, TimeUnit.SECONDS))
            val published = update
            assertEquals("revision ${index + 1} failed", MarklineStreamRenderStatus.PUBLISHED, published?.status)
            assertNotEquals(0L, published?.document?.getDocumentGeneration() ?: 0L)
            published?.document?.close()
        }

        val finished = CountDownLatch(1)
        var finalUpdate: MarklineStreamUpdate? = null
        stream.finish { update ->
            finalUpdate = update
            finished.countDown()
        }
        assertTrue(finished.await(10, TimeUnit.SECONDS))
        assertTrue(finalUpdate?.published == true)
        assertTrue(finalUpdate?.final == true)
        finalUpdate?.document?.close()
        stream.close()
        assertEquals(0L, MarklineEngine.nativeHandleTelemetry().stream.live)
        assertEquals(0L, MarklineEngine.nativeHandleTelemetry().document.live)
    }

    @Test
    fun customGeneratorRegisteredAfterStreamCreationIsUsedByParser() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val layoutCalls = AtomicInteger()
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        stream.registerViewGenerator("stream-widget", object : ICustomViewGenerator {
            override fun createView(name: String, attribute: Map<String, String>): IView = StreamTestCustomView()
            override fun layoutView(name: String, attribute: Map<String, String>): FloatArray {
                layoutCalls.incrementAndGet()
                return floatArrayOf(20f, 10f, 0f)
            }
        })
        val completed = CountDownLatch(1)
        var update: MarklineStreamUpdate? = null
        stream.appendChunk("before <stream-widget /> after\n\n") {
            update = it
            completed.countDown()
        }
        assertTrue(completed.await(10, TimeUnit.SECONDS))
        assertTrue(update?.published == true)
        assertEquals(1, layoutCalls.get())
        assertTrue(update?.document?.hasCustomViews() == true)
        update?.document?.close()
        stream.close()
    }

    private fun chunksForSource(source: String, targetLength: Int): List<String> {
        val iterator = BreakIterator.getCharacterInstance(Locale.ROOT)
        iterator.setText(source)
        val chunks = mutableListOf<String>()
        val chunk = StringBuilder()
        var start = iterator.first()
        var end = iterator.next()
        while (end != BreakIterator.DONE) {
            chunk.append(source.substring(start, end))
            if (chunk.length >= targetLength) {
                chunks.add(chunk.toString())
                chunk.setLength(0)
            }
            start = end
            end = iterator.next()
        }
        if (chunk.isNotEmpty()) chunks.add(chunk.toString())
        return chunks
    }
}

private class StreamTestCustomView : IView {
    override fun setX(x: Double) = Unit
    override fun setY(y: Double) = Unit
    override fun getViewWidth(): Double = 20.0
    override fun getViewHeight(): Double = 10.0
    override fun getViewDepth(): Double = 0.0
    override fun getAndroidView(context: Context): View = View(context)
    override fun paintAndroidView(graphics2D: Graphics2D) = Unit
}
