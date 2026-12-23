//
//  MarklineCustomViewTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/17/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.runtime.DocumentBuildSession

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.Looper
import android.os.Handler
import android.util.TypedValue
import android.view.View
import android.widget.TextView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.Callable
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger

@RunWith(AndroidJUnit4::class)
class MarklineCustomViewTest {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private fun application(): Application = (instrumentation.targetContext.applicationContext as Application).also {
        MarklineEngine.init(it)
    }

    private fun param(content: String = "before <badge>Ready</badge> after", views: Map<String, CustomViewParam> = emptyMap()) = MarklineParam(
        content, MLSize(240f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), customViews = views
    )

    private fun buildOffMain(param: MarklineParam): MarklineDocument {
        val worker = Executors.newSingleThreadExecutor()
        return try {
            worker.submit(Callable {
                assertNotEquals(Looper.getMainLooper(), Looper.myLooper())
                requireNotNull(MarklineEngine.buildDocument(param))
            }).get(30, TimeUnit.SECONDS)
        } finally { worker.shutdownNow() }
    }

    private fun draw(view: MarklineView) {
        val bitmap = Bitmap.createBitmap(view.width, view.height, Bitmap.Config.ARGB_8888)
        try { view.draw(Canvas(bitmap)) } finally { bitmap.recycle() }
    }

    @Test fun unchangedAttachmentsStayMountedAcrossPublicationsAndChangedOnesAreReplaced() {
        val context = application()
        val created = AtomicInteger()
        val callbacks = CustomViewParam({ CustomViewSize(48.0, 20.0) }, { ctx, attrs, _, _, _ ->
            created.incrementAndGet()
            TextView(ctx).apply { text = attrs.getValue("content"); tag = "stable-badge" }
        })
        val sources = listOf(
            "<badge>Ready</badge> <badge>Ready</badge> tail",
            "<badge>Ready</badge> <badge>Ready</badge> tail grows",
            "<badge>Changed</badge> <badge>Ready</badge> tail grows again",
            "No attachments remain"
        )
        val documents = sources.map { buildOffMain(param(it, mapOf("badge" to callbacks))) }
        try {
            instrumentation.runOnMainSync {
                val host = MarklineView(context)
                val width = (240 * context.resources.displayMetrics.density).toInt()
                fun publish(index: Int) {
                    host.mountDocument(documents[index])
                    host.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                        View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED))
                    host.layout(0, 0, width, host.measuredHeight)
                    draw(host)
                }
                try {
                    publish(0)
                    val first = (0 until host.childCount).map { host.getChildAt(it) }.filterIsInstance<TextView>()
                    assertEquals(2, first.size)
                    assertNotSame(first[0], first[1])
                    assertEquals(2, created.get())
                    host.mountDocument(documents[1])
                    first.forEach { assertSame("adoption must not detach a visible attachment", host, it.parent) }
                    draw(host)
                    assertEquals("unchanged publication must not recreate attachments", 2, created.get())
                    first.forEach { assertSame(host, it.parent) }
                    publish(2)
                    assertEquals("only the changed attachment is recreated", 3, created.get())
                    assertEquals(1, first.count { it.parent === host })
                    publish(3)
                    assertTrue((0 until host.childCount).none { host.getChildAt(it) is TextView })
                } finally { host.release() }
            }
        } finally { documents.forEach { it.close() } }
    }

    @Test fun constrainedMeasurementUsesQuoteWidthAndDefersNativeCreation() {
        val context = application()
        val measured = AtomicInteger()
        val rendered = AtomicInteger()
        var measuredWidth = 0.0
        val callbacks = CustomViewParam.measured(
            measureFunc = { attributes, constraints ->
                assertNotEquals(Looper.getMainLooper(), Looper.myLooper())
                assertEquals("Ready", attributes["content"])
                assertTrue(constraints.maxWidth > 0 && constraints.maxWidth < 240)
                assertTrue(constraints.fontSize > 0)
                measuredWidth = constraints.maxWidth
                measured.incrementAndGet()
                CustomViewSize(constraints.maxWidth, 4800 / constraints.maxWidth, 4.0)
            },
            renderFunc = { nativeContext, attributes, width, height, depth ->
                assertEquals(Looper.getMainLooper(), Looper.myLooper())
                assertEquals(measuredWidth, width, 0.01)
                assertEquals(4800 / width, height, 0.01)
                assertEquals(4.0, depth, 0.01)
                assertEquals(width, attributes.getValue("width").toDouble(), 0.01)
                rendered.incrementAndGet()
                TextView(nativeContext).apply { text = "adaptive" }
            }
        )
        buildOffMain(param("> <badge>Ready</badge>", mapOf("badge" to callbacks))).use { document ->
            assertTrue(measured.get() > 0)
            assertEquals(0, rendered.get())
            instrumentation.runOnMainSync {
                val view = MarklineView(context)
                try {
                    view.mountDocument(document)
                    val width = (240 * context.resources.displayMetrics.density).toInt()
                    view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED))
                    view.layout(0, 0, width, view.measuredHeight)
                    draw(view)
                    assertEquals(1, rendered.get())
                } finally { view.release() }
            }
        }
    }

    @Test fun backgroundBuildDefersNativeCreationAndUsesMeasuredBaseline() {
        val context = application()
        val measured = AtomicInteger()
        val rendered = AtomicInteger()
        var renderFailure: Throwable? = null
        val callbacks = CustomViewParam(
            layoutFunc = { attributes ->
                assertNotEquals(Looper.getMainLooper(), Looper.myLooper())
                assertEquals("Ready", attributes["content"])
                measured.incrementAndGet()
                CustomViewSize(72.0, 15.0, 5.0)
            },
            renderFunc = { nativeContext, attributes, width, height, depth ->
                try {
                    assertEquals(Looper.getMainLooper(), Looper.myLooper())
                    // Layout geometry passes through Float before the render callback.
                    assertEquals(72.0, width, 0.00001)
                    assertEquals(15.0, height, 0.00001)
                    assertEquals(5.0, depth, 0.00001)
                } catch (failure: Throwable) {
                    renderFailure = failure
                    throw failure
                }
                rendered.incrementAndGet()
                TextView(nativeContext).apply { text = attributes.getValue("content"); tag = "callback-badge" }
            }
        )
        buildOffMain(param(views = mapOf("badge" to callbacks))).use { document ->
            assertEquals(1, measured.get())
            assertEquals(0, rendered.get())
            assertTrue(document.getHeight() > 0)
            val wrapper = document.attachmentViews.single()
            assertEquals(72.0, wrapper.getViewWidth(), 0.0)
            assertEquals(15.0, wrapper.getViewHeight(), 0.0)
            assertEquals(5.0, wrapper.getViewDepth(), 0.0)
            instrumentation.runOnMainSync {
                val view = MarklineView(context)
                try {
                    view.mountDocument(document)
                    val width = (240 * context.resources.displayMetrics.density).toInt()
                    view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED))
                    view.layout(0, 0, view.measuredWidth, view.measuredHeight)
                    draw(view)
                    draw(view)
                    renderFailure?.let { throw it }
                    assertEquals("view=${view.width}x${view.height}, document=${document.getHeight()}", 1, rendered.get())
                    val badge = view.findViewWithTag<TextView>("callback-badge")
                    assertNotNull(badge)
                    assertEquals("Ready", badge.text.toString())
                    assertEquals(kotlin.math.ceil(20 * context.resources.displayMetrics.density.toDouble()).toInt(), badge.layoutParams.height)
                } finally { view.release() }
            }
        }
    }

    @Test fun parameterSnapshotAndEveryCopyRetainCallbacks() {
        application()
        val callbacks = CustomViewParam({ CustomViewSize(24.0, 12.0) }, { context, _, _, _, _ -> View(context) })
        val source = linkedMapOf("badge" to callbacks)
        val initial = param(views = source)
        initial.presentationSourceEnd = 7L
        source.clear()
        assertSame(callbacks, initial.customViews["badge"])
        val copies = listOf(initial.withMaxWidth(MLSize(160f, TypedValue.COMPLEX_UNIT_DIP)), initial.withContent("next"), initial.withLayoutStyle(MarklineStyle()))
        copies.forEach { assertSame(callbacks, it.customViews["badge"]) }
        assertEquals(7L, copies[0].presentationSourceEnd)
        assertEquals(-1L, copies[1].presentationSourceEnd)
        assertEquals(7L, copies[2].presentationSourceEnd)
        var immutable = false
        try { (initial.customViews as MutableMap).clear() } catch (_: UnsupportedOperationException) { immutable = true }
        assertTrue(immutable)
    }

    @Test fun nativeViewAccessOnWorkerIsRejectedBeforeFactoryRuns() {
        val context = application()
        val rendered = AtomicInteger()
        val callbacks = CustomViewParam({ CustomViewSize(24.0, 12.0) }, { nativeContext, _, _, _, _ ->
            rendered.incrementAndGet()
            View(nativeContext)
        })
        buildOffMain(param(views = mapOf("badge" to callbacks))).use { document ->
            var rejected = false
            try { document.attachmentViews.single().getAndroidView(context) } catch (_: IllegalStateException) { rejected = true }
            assertTrue(rejected)
            assertEquals(0, rendered.get())
        }
    }

    @Test fun renderReceivesNormalizedDimensionsWithoutSecondMeasurement() {
        val context = application()
        val measured = AtomicInteger()
        val callbacks = CustomViewParam({
            measured.incrementAndGet()
            CustomViewSize(40000.0, -2.0, 4.0)
        }, { nativeContext, _, width, height, depth ->
            assertEquals(32768.0, width, 0.0)
            assertEquals(0.0, height, 0.0)
            assertEquals(4.0, depth, 0.0)
            View(nativeContext)
        })
        buildOffMain(param(views = mapOf("badge" to callbacks))).use { document ->
            val wrapper = document.attachmentViews.single()
            assertEquals(1, measured.get())
            instrumentation.runOnMainSync { wrapper.getAndroidView(context) }
            assertEquals(1, measured.get())
        }
    }

    @Test fun independentConcurrentBuildsKeepEachAttachmentsAttributesAndSize() {
        val context = application()
        val measured = AtomicInteger()
        val rendered = AtomicInteger()
        val callbacks = CustomViewParam({ attributes ->
            assertNotEquals(Looper.getMainLooper(), Looper.myLooper())
            measured.incrementAndGet()
            CustomViewSize(24.0 + attributes.getValue("id").toInt(), 16.0, 4.0)
        }, { nativeContext, attributes, width, _, _ ->
            assertEquals(Looper.getMainLooper(), Looper.myLooper())
            assertEquals(24.0 + attributes.getValue("id").toInt(), width, 0.0)
            rendered.incrementAndGet()
            TextView(nativeContext).apply { text = attributes.getValue("content") }
        })
        val worker = Executors.newFixedThreadPool(8)
        val documents = mutableListOf<MarklineDocument>()
        try {
            val tasks = (0 until 32).map { index -> Callable {
                requireNotNull(MarklineEngine.buildDocument(param("before <badge id=\"$index\">Value $index</badge> after", mapOf("badge" to callbacks))))
            } }
            val futures = worker.invokeAll(tasks)
            futures.forEach { documents.add(it.get(30, TimeUnit.SECONDS)) }
            assertEquals(32, measured.get())
            assertEquals(0, rendered.get())
            instrumentation.runOnMainSync {
                documents.forEachIndexed { index, document ->
                    val native = document.attachmentViews.single().getAndroidView(context) as TextView
                    assertEquals("Value $index", native.text.toString())
                }
            }
            assertEquals(32, rendered.get())
        } finally {
            documents.forEach { it.close() }
            worker.shutdownNow()
        }
    }

    @Test fun streamAndDeliveredDocumentRetainFactoriesAfterStreamClose() {
        val context = application()
        val measured = AtomicInteger()
        val rendered = AtomicInteger()
        val callbacks = CustomViewParam({
            assertNotEquals(Looper.getMainLooper(), Looper.myLooper())
            measured.incrementAndGet()
            CustomViewSize(72.0, 15.0, 5.0)
        }, { nativeContext, attributes, _, _, _ ->
            assertEquals(Looper.getMainLooper(), Looper.myLooper())
            rendered.incrementAndGet()
            TextView(nativeContext).apply { text = attributes.getValue("content") }
        })
        val stream = MarklineStream(param("", mapOf("badge" to callbacks)))
        fun awaitDocument(submit: ((MarklineStreamUpdate) -> Unit) -> Unit): MarklineDocument {
            val done = CountDownLatch(1)
            var result: MarklineStreamUpdate? = null
            submit { result = it; done.countDown() }
            assertTrue(done.await(20, TimeUnit.SECONDS))
            assertTrue(requireNotNull(result).published)
            return requireNotNull(result?.document)
        }
        try {
            awaitDocument { stream.appendChunk("before <badge>Stream</badge> after\n\nPending", it) }.close()
            val document = awaitDocument { stream.finish(it) }
            document.use {
                stream.close()
                assertTrue(measured.get() > 0)
                assertEquals(0, rendered.get())
                assertSame(callbacks, it.param.customViews["badge"])
                assertFalse(it.requiresCustomRelayoutHandler())
                instrumentation.runOnMainSync {
                    assertEquals("Stream", (it.attachmentViews.single().getAndroidView(context) as TextView).text.toString())
                }
                buildOffMain(it.param.withMaxWidth(MLSize(160f, TypedValue.COMPLEX_UNIT_DIP))).use { rebuilt ->
                    assertEquals(1, rebuilt.attachmentViews.size)
                    assertSame(callbacks, rebuilt.param.customViews["badge"])
                }
            }
        } finally { stream.close() }
    }

    @Test fun appearanceUpdateRebuildsCallbacksOffMainWithoutHostHandler() {
        val context = application()
        val measured = AtomicInteger()
        val rendered = AtomicInteger()
        val callbacks = CustomViewParam({
            assertNotEquals(Looper.getMainLooper(), Looper.myLooper())
            measured.incrementAndGet()
            CustomViewSize(72.0, 15.0, 5.0)
        }, { nativeContext, _, _, _, _ -> rendered.incrementAndGet(); View(nativeContext) })
        buildOffMain(param(views = mapOf("badge" to callbacks))).use { original ->
            lateinit var view: MarklineView
            val done = CountDownLatch(1)
            val accepted = AtomicBoolean()
            instrumentation.runOnMainSync {
                view = MarklineView(context)
                view.mountDocument(original)
                view.updateAppearance(param().withMaxWidth(MLSize(160f, TypedValue.COMPLEX_UNIT_DIP))) {
                    accepted.set(it)
                    done.countDown()
                }
            }
            try {
                assertTrue(done.await(20, TimeUnit.SECONDS))
                assertTrue(accepted.get())
                assertEquals(2, measured.get())
                assertEquals(0, rendered.get())
                instrumentation.runOnMainSync {
                    val field = MarklineView::class.java.getDeclaredField("document").apply { isAccessible = true }
                    val rebuilt = field.get(view) as MarklineDocument
                    assertSame(callbacks, rebuilt.param.customViews["badge"])
                    assertFalse(rebuilt.requiresCustomRelayoutHandler())
                }
            } finally { instrumentation.runOnMainSync { view.release() } }
        }
    }

    @Test fun widthChangesRebuildAttachmentsWithoutCreatingViewsOnWorker() {
        val context = application()
        val measured = AtomicInteger()
        val rendered = AtomicInteger()
        val callbacks = CustomViewParam({
            assertNotEquals(Looper.getMainLooper(), Looper.myLooper())
            measured.incrementAndGet()
            CustomViewSize(72.0, 15.0, 5.0)
        }, { nativeContext, _, _, _, _ ->
            assertEquals(Looper.getMainLooper(), Looper.myLooper())
            rendered.incrementAndGet()
            View(nativeContext)
        })
        val source = "before <badge>Ready</badge> after with enough text to wrap at a narrow width"
        buildOffMain(param(source, mapOf("badge" to callbacks))).use { original ->
            lateinit var view: MarklineView
            val field = MarklineView::class.java.getDeclaredField("document").apply { isAccessible = true }
            val main = Handler(Looper.getMainLooper())
            instrumentation.runOnMainSync {
                view = MarklineView(context)
                view.mountDocument(original)
            }
            try {
                for (logicalWidth in listOf(160, 280)) {
                    val width = (logicalWidth * context.resources.displayMetrics.density).toInt()
                    val done = CountDownLatch(1)
                    val checkAdoption = object : Runnable {
                        override fun run() {
                            val current = field.get(view) as MarklineDocument
                            if (kotlin.math.abs(current.param.logicalMaxWidth() - width / context.resources.displayMetrics.density.toDouble()) < 0.01) {
                                done.countDown()
                            } else main.postDelayed(this, 10)
                        }
                    }
                    instrumentation.runOnMainSync {
                        view.layout(0, 0, width, 500)
                        main.post(checkAdoption)
                    }
                    try { assertTrue("width rebuild timed out", done.await(20, TimeUnit.SECONDS)) }
                    finally { main.removeCallbacks(checkAdoption) }
                    instrumentation.runOnMainSync {
                        val current = field.get(view) as MarklineDocument
                        assertSame(callbacks, current.param.customViews["badge"])
                        assertEquals(1, current.attachmentViews.size)
                    }
                }
                assertEquals(3, measured.get())
                assertEquals(0, rendered.get())
                instrumentation.runOnMainSync { draw(view) }
                assertEquals(1, rendered.get())
            } finally { instrumentation.runOnMainSync { view.release() } }
        }
    }

    @Test fun invalidTagRegistrationDoesNotLeakNativeGeneratorHandle() {
        application()
        val callbacks = CustomViewParam({ CustomViewSize(24.0, 12.0) }, { context, _, _, _, _ -> View(context) })
        val initial = MarklineEngine.nativeHandleTelemetry().customGenerator.live
        for (name in listOf("not a tag", "img")) {
            var rejected = false
            try { DocumentBuildSession(param(views = mapOf(name to callbacks))).close() } catch (_: IllegalArgumentException) { rejected = true }
            assertTrue(rejected)
            assertEquals(initial, MarklineEngine.nativeHandleTelemetry().customGenerator.live)
        }
    }
}
