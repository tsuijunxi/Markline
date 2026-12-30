//
//  MarklineStreamTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.util.TypedValue
import android.view.View
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotSame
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
    @Test fun finishingOneStreamDoesNotInvalidateAnotherWorkersGrammar() {
        val app = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(app)
        val param = MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
        fun stream() = MarklineStream(param, schedulingPolicy = MarklineStreamSchedulingPolicy.ADAPTIVE)
        fun publish(send: ((MarklineStreamUpdate) -> Unit) -> Long): MarklineDocument {
            val done = CountDownLatch(1)
            var response: MarklineStreamUpdate? = null
            var main = false
            check(send {
                main = android.os.Looper.myLooper() == android.os.Looper.getMainLooper()
                response = it
                done.countDown()
            } > 0)
            check(done.await(10, TimeUnit.SECONDS) && main)
            val update = checkNotNull(response)
            check(update.published)
            return checkNotNull(update.document)
        }
        fun source(i: Int) = "~~~cpp\nint value = $i;\n~~~\n\n~~~typescript\nconst value: number = $i;\n~~~\n\nTail"
        stream().use { active ->
            publish { active.replaceContent(source(0), it) }.use { original ->
                repeat(4) { i ->
                    stream().use { other ->
                        publish { other.replaceContent(source(i), it) }.close()
                        publish { other.finish(it) }.use { check(it.getCodeBlocks().size == 2) }
                    }
                    // The first worker must still be able to query and edit its trees.
                    publish { active.replaceContent(source(i + 1), it) }.use {
                        check(it.getCodeBlocks().size == 2 && it.getHeight() > 0)
                    }
                }
                publish { active.finish(it) }.use { check(it.getCodeBlocks().size == 2) }
                check(original.getCodeBlocks().size == 2 && original.getHeight() > 0)
            }
        }
    }

    private fun awaitUpdate(stream: MarklineStream, content: String, replace: Boolean): MarklineStreamUpdate {
        val done = CountDownLatch(1)
        var result: MarklineStreamUpdate? = null
        val completion: (MarklineStreamUpdate) -> Unit = { result = it; done.countDown() }
        if (replace) stream.replaceContent(content, completion) else stream.appendChunk(content, completion)
        assertTrue(done.await(10, TimeUnit.SECONDS))
        return requireNotNull(result).also { assertTrue(it.published) }
    }

    @Test fun cachedLatexKeepsPublicationViewsIndependentAndInvalidatesEditedBodies() {
        val app = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(app)
        val calls = AtomicInteger()
        val registration = CustomElementRegistration.cachedLatex { request, _ ->
            calls.incrementAndGet()
            val width = if (request.body == "x") 24.0 else 48.0
            PreparedCustomElement.hosted(CustomElementSize(width, 14.0)) { context, _, _ -> View(context) }
        }
        val param = MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), customElements = listOf(registration), enableMath = true)
        MarklineStream(param).use { stream ->
            val initial = "Before $" + "x$ after"
            requireNotNull(awaitUpdate(stream, initial, true).document).use { first ->
                val original = first.attachmentViews.single()
                requireNotNull(awaitUpdate(stream, " more", false).document).use { next ->
                    assertNotSame(original, next.attachmentViews.single())
                    assertEquals(1, calls.get())
                }
                requireNotNull(awaitUpdate(stream, initial.replace("x", "y"), true).document).use { edited ->
                    assertEquals(2, calls.get())
                    assertEquals(48.0, edited.attachmentViews.single().getViewWidth(), 0.01)
                    assertEquals(24.0, original.getViewWidth(), 0.01)
                }
            }
        }
    }

    @Test fun adaptiveBurstCompletesEveryCallbackAndPublishesFinalContent() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val param = MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
        val stream = MarklineStream(param, schedulingPolicy = MarklineStreamSchedulingPolicy.ADAPTIVE)
        val count = 100
        val callbacks = IntArray(count + 1)
        val done = CountDownLatch(count + 1)
        var finalContent: String? = null
        try {
            fun record(index: Int, update: MarklineStreamUpdate) {
                callbacks[index]++
                if (index == count && update.final && update.published) finalContent = update.document?.param?.content
                update.document?.close()
                done.countDown()
            }
            repeat(count) { index -> stream.appendChunk("a") { record(index, it) } }
            stream.finish { record(count, it) }
            assertTrue(done.await(10, TimeUnit.SECONDS))
            assertTrue(callbacks.all { it == 1 })
            assertEquals("a".repeat(count), finalContent)
        } finally { stream.close() }
    }

    @Test fun fullFallbackReusesSemanticPrefixAndKeepsOldPublication() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val param = MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
        val stream = MarklineStream(param, preparesPlayback = true)
        val source = "# Stable\n\n中文 **加粗**，emoji 👩🏽‍💻.\n\n[link][ref]\n\n[ref]: https://example.test/one\n\nTail."
        try {
            requireNotNull(awaitUpdate(stream, source, true).document).use { old ->
                val oldText = old.getRawContent()
                val oldHeight = old.getHeight()
                val next = awaitUpdate(stream, " More.", false)
                val profile = requireNotNull(next.profile)
                assertEquals(MarklineStreamParseMode.FULL_FALLBACK, profile.parseMode)
                assertEquals(0L, profile.reusedAstBlockCount)
                assertTrue(profile.reusedRenderObjectBlockCount > 0L)
                requireNotNull(next.document).use { actual ->
                    requireNotNull(MarklineEngine.buildDocument(param.withContent(source + " More."))).use { full ->
                        assertEquals(full.getRawContent(), actual.getRawContent())
                        assertEquals(full.getWidth(), actual.getWidth())
                        assertEquals(full.getHeight(), actual.getHeight())
                        val a = actual.playbackFrame(Double.POSITIVE_INFINITY)
                        val b = full.playbackFrame(Double.POSITIVE_INFINITY)
                        assertEquals(b.text, a.text)
                        assertEquals(b.total, a.total, 0.0001)
                    }
                }
                assertEquals(oldText, old.getRawContent())
                assertEquals(oldHeight, old.getHeight())
            }
        } finally { stream.close() }
    }

    @Test fun mathFallbackHonorsCapturedExtensionPolicy() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val source = "First.\n\nSecond.\n\n$$\nx+y\n$$\n\nTail."
        for (enabled in listOf(false, true)) {
            val param = MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), enableMath = enabled)
            val stream = MarklineStream(param, preparesPlayback = true)
            try {
                awaitUpdate(stream, source, true).document?.close()
                val next = awaitUpdate(stream, " More.", false)
                assertEquals(if (enabled) MarklineStreamParseMode.FULL_FALLBACK else MarklineStreamParseMode.INCREMENTAL,
                    requireNotNull(next.profile).parseMode)
                requireNotNull(next.document).use { actual ->
                    requireNotNull(MarklineEngine.buildDocument(param.withContent(source + " More."))).use { full ->
                        assertEquals(full.getRawContent(), actual.getRawContent())
                        assertEquals(full.getHeight(), actual.getHeight())
                        assertEquals(full.playbackFrame(Double.POSITIVE_INFINITY).text,
                            actual.playbackFrame(Double.POSITIVE_INFINITY).text)
                    }
                }
            } finally { stream.close() }
        }
    }

    @Test fun playbackPreparationOptionPreservesFinalContent() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
        for (enabled in listOf(false, true)) {
            val param = MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
            val stream = MarklineStream(param, preparesPlayback = enabled)
            try {
                assertEquals(enabled, stream.preparesPlayback)
                val done = CountDownLatch(1)
                var update: MarklineStreamUpdate? = null
                stream.replaceContent("正文 **Bold** 🇨🇳") { update = it; done.countDown() }
                assertTrue(done.await(10, TimeUnit.SECONDS))
                assertTrue(requireNotNull(update).published)
                requireNotNull(update?.document).use { document ->
                    val frame = document.playbackFrame(Double.POSITIVE_INFINITY)
                    assertTrue(frame.complete)
                    assertTrue(frame.text.contains("正文"))
                }
            } finally { stream.close() }
        }
    }

    @Test
    fun pendingTailRemeasuresCustomViewsWithoutPublishingIncompleteSource() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val creations = AtomicInteger()
        val height = AtomicInteger(10)
        val widget = testHostedElement({ creations.incrementAndGet(); CustomElementSize(20.0, height.get().toDouble()) },
            { context, _, _, _, _ -> View(context) })
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), customElements = elements(mapOf("publication-widget" to widget))))
        fun awaitDocument(submit: (((MarklineStreamUpdate) -> Unit)) -> Unit): MarklineDocument {
            val done = CountDownLatch(1)
            var result: MarklineStreamUpdate? = null
            submit { result = it; done.countDown() }
            assertTrue(done.await(10, TimeUnit.SECONDS))
            assertTrue(requireNotNull(result).published)
            return requireNotNull(result?.document)
        }
        try {
            val first = awaitDocument { stream.appendChunk("Before <publication-widget /> after.\n\n![pending", it) }
            val owner = first.attachmentViews.single()
            val visible = requireNotNull(first.getRawContent())
            assertTrue(!visible.contains("![pending"))
            val created = creations.get()
            val firstHeight = first.getHeight()
            first.close()
            height.set(96)
            val next = awaitDocument { stream.appendChunk(" grows", it) }
            try {
                assertEquals(created + 1, creations.get())
                assertTrue(next.getHeight() > firstHeight)
                assertEquals(visible, next.getRawContent())
                assertTrue(next.param.content.endsWith("![pending grows"))
                assertTrue(next.hasHostDefinedCustomViews())
                assertNotSame(owner, next.attachmentViews.single())
                assertEquals(10.0, owner.getViewHeight(), 0.0)
                assertEquals(96.0, next.attachmentViews.single().getViewHeight(), 0.0)
            } finally { next.close() }
            awaitDocument { stream.replaceContent("# Plain\n\nPending", it) }.use {
                assertTrue(it.attachmentViews.isEmpty())
                assertTrue(!it.hasHostDefinedCustomViews())
            }
        } finally { stream.close() }
    }

    @Test
    fun supersededMainThreadDeliveryStillCompletesWithStaleStatus() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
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
        MarklineEngine.init(application)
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
        MarklineEngine.init(application)
        val sources = java.util.Collections.synchronizedList(mutableListOf<String>())
        val wrapped = CountDownLatch(2)
        val firstDelivered = CountDownLatch(1)
        val layoutCalls = AtomicInteger()
        lateinit var stream: MarklineStream
        val probe = testHostedElement({
            if (layoutCalls.incrementAndGet() == 1) {
                stream.appendChunk(" later") {
                    sources.add(it.document?.param?.content.orEmpty())
                    it.document?.close()
                    wrapped.countDown()
                }
            } else { check(firstDelivered.await(10, TimeUnit.SECONDS)) }
            CustomElementSize(20.0, 10.0)
        }, { context, _, _, _, _ -> View(context) })
        stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), customElements = elements(mapOf("source-probe" to probe))))
        val initial = "before <source-probe /> after\n\n"
        try {
            stream.appendChunk(initial) {
                sources.add(it.document?.param?.content.orEmpty())
                it.document?.close()
                firstDelivered.countDown()
                wrapped.countDown()
            }
            assertTrue(wrapped.await(15, TimeUnit.SECONDS))
            assertEquals(listOf(initial, initial + " later"), sources.toList())
        } finally { firstDelivered.countDown(); stream.close() }
    }

    @Test
    fun streamCapturesCustomFactoriesBeforeFirstRequest() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val originals = AtomicInteger()
        val late = AtomicInteger()
        val definitions = mutableMapOf("original-widget" to testHostedElement(
            { originals.incrementAndGet(); CustomElementSize(20.0, 10.0) }, { context, _, _, _, _ -> View(context) }))
        val param = MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), customElements = elements(definitions))
        val stream = MarklineStream(param)
        val done = CountDownLatch(1)
        var update: MarklineStreamUpdate? = null
        try {
            definitions.clear()
            definitions["late-widget"] = testHostedElement(
                { late.incrementAndGet(); CustomElementSize(20.0, 10.0) }, { context, _, _, _, _ -> View(context) })
            stream.appendChunk("<original-widget /> <late-widget>fallback</late-widget>\n\n") {
                update = it; done.countDown()
            }
            assertTrue(done.await(10, TimeUnit.SECONDS))
            assertTrue(update?.published == true)
            assertEquals(1, originals.get())
            assertEquals(0, late.get())
            assertTrue(update?.document?.hasCustomViews() == true)
            assertTrue(update?.document?.getRawContent().orEmpty().contains("fallback"))
        } finally { update?.document?.close(); stream.close() }
    }

    @Test
    fun stableParagraphProjectionIsSharedAndFinishDoesNotRegenerateGlyphs() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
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
            awaitUpdate { completion -> stream.appendChunk("Stable **paragraph**.\n\nSecond stable paragraph.\n\nTail", completion) }.document.use {
                assertTrue(requireNotNull(it?.getRawContent()).contains("Tail"))
            }
            val next = awaitUpdate { completion -> stream.appendChunk(" grows\n\n", completion) }
            next.document.use {
                val metrics = requireNotNull(next.profile).buildMetrics
                // The two stable paragraphs are already visible; only the growing tail is projected again.
                assertTrue(requireNotNull(it?.getRawContent()).contains("Tail grows"))
                assertEquals(2L, metrics.getValue("reusedParagraphCount"))
                assertEquals(1L, metrics.getValue("paragraphCount"))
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
        MarklineEngine.init(application)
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
            // Semantic prefix validation also protects paragraph-cache reuse
            // when render-object cloning is disabled.
            assertTrue(measured.reuseCheckDurationMillis > 0.0)
            assertTrue(measured.reuseCheckDurationMillis <= measured.prepareDurationMillis)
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
        MarklineEngine.init(application)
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
        MarklineEngine.init(application)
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
        MarklineEngine.init(application)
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
        MarklineEngine.init(application)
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
        MarklineEngine.init(application)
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
    fun parameterCustomViewIsUsedByStreamingParser() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val layoutCalls = AtomicInteger()
        val widget = testHostedElement({ layoutCalls.incrementAndGet(); CustomElementSize(20.0, 10.0) },
            { context, _, _, _, _ -> View(context) })
        val stream = MarklineStream(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), customElements = elements(mapOf("stream-widget" to widget))))
        val completed = CountDownLatch(1)
        var update: MarklineStreamUpdate? = null
        try {
            stream.appendChunk("before <stream-widget /> after\n\n") { update = it; completed.countDown() }
            assertTrue(completed.await(10, TimeUnit.SECONDS))
            assertTrue(update?.published == true)
            assertEquals(1, layoutCalls.get())
            assertTrue(update?.document?.hasCustomViews() == true)
        } finally { update?.document?.close(); stream.close() }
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
    @Test fun bufferedSchedulingKeepsAllInputAndFinishesWithoutDemand() {
        MarklineEngine.init(InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application)
        val param = MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
        val stream = MarklineStream(param)
        assertEquals(MarklineStreamSchedulingPolicy.PLAYBACK_BUFFERED, stream.schedulingPolicy)
        val first = CountDownLatch(1)
        val callbacks = CountDownLatch(21)
        val failures = java.util.Collections.synchronizedList(mutableListOf<Throwable>())
        val seen = java.util.Collections.synchronizedSet(mutableSetOf<Long>())
        val publishedTail = AtomicInteger()
        try {
            stream.setBuildDemand(false)
            stream.appendChunk("First paragraph.\n\n") {
                try { assertTrue(it.published) } catch (t: Throwable) { failures.add(t) }
                finally { it.document?.close(); first.countDown() }
            }
            assertTrue(first.await(10, TimeUnit.SECONDS))
            repeat(20) {
                stream.appendChunk("中文 **bold** 😀\n\n") {
                    if (!seen.add(it.revision)) failures.add(AssertionError("Duplicate callback: ${it.revision}"))
                    if (it.published) publishedTail.incrementAndGet()
                    it.document?.close(); callbacks.countDown()
                }
            }
            Thread.sleep(150)
            assertEquals(0, publishedTail.get())
            stream.finish {
                try {
                    assertTrue(seen.add(it.revision))
                    assertTrue(it.published); assertTrue(it.final)
                    val final = requireNotNull(it.document)
                    val full = requireNotNull(MarklineEngine.buildDocument(param.withContent(stream.content)))
                    try {
                        assertEquals(stream.content, final.sourceContent())
                        assertEquals(full.getRawContent(), final.getRawContent())
                        assertEquals(full.getHeight(), final.getHeight())
                    } finally { full.close() }
                } catch (t: Throwable) { failures.add(t) }
                finally { it.document?.close(); callbacks.countDown() }
            }
            assertTrue(callbacks.await(15, TimeUnit.SECONDS))
            assertTrue(failures.toString(), failures.isEmpty())
        } finally { stream.close() }
    }

    @Test fun bufferedSchedulingDemandResumesAndCancelCompletesPending() {
        MarklineEngine.init(InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application)
        val param = MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
        val stream = MarklineStream(param, true, MarklineStreamSchedulingPolicy.PLAYBACK_BUFFERED)
        fun awaitSubmit(submit: (((MarklineStreamUpdate) -> Unit)) -> Unit): MarklineStreamUpdate {
            val done = CountDownLatch(1)
            var result: MarklineStreamUpdate? = null
            submit { result = it; done.countDown() }
            assertTrue(done.await(10, TimeUnit.SECONDS))
            return requireNotNull(result)
        }
        try {
            stream.setBuildDemand(false)
            awaitSubmit { stream.appendChunk("First.\n\n", it) }.document?.close()
            val done = CountDownLatch(1)
            var resumed: MarklineStreamUpdate? = null
            stream.appendChunk("Second.\n\n") { resumed = it; done.countDown() }
            assertTrue(!done.await(150, TimeUnit.MILLISECONDS))
            stream.setBuildDemand(true)
            assertTrue(done.await(10, TimeUnit.SECONDS)); assertTrue(resumed?.published == true)
            resumed?.document?.close()
            stream.setBuildDemand(false)
            val stale = awaitSubmit { completion ->
                stream.appendChunk("Cancelled tail", completion)
                stream.cancel()
            }
            assertEquals(MarklineStreamRenderStatus.STALE, stale.status)
        } finally { stream.close() }
    }

}
