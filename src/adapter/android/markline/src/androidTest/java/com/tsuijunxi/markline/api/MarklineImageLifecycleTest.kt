//
//  MarklineImageLifecycleTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.drawable.BitmapDrawable
import android.util.TypedValue
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.ViewConfiguration
import android.os.SystemClock
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.TextView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.R
import com.tsuijunxi.markline.native_.plugin.CustomImageView
import com.tsuijunxi.markline.native_.utils.RetryImageLayout
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.After
import org.junit.Assert.*
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import java.util.UUID
import java.util.concurrent.atomic.AtomicBoolean

@RunWith(AndroidJUnit4::class)
class MarklineImageLifecycleTest {
    private data class Request(val receiver: ImageView, val callback: IImageLoader.ILoadResult)
    private class Loader : IImageLoader, IImageLoader.Cancellable {
        val requests = mutableListOf<Request>()
        val cancelled = mutableListOf<ImageView>()
        override fun load(imageview: ImageView, url: String, callback: IImageLoader.ILoadResult?) { requests.add(Request(imageview, requireNotNull(callback))) }
        override fun cancel(imageview: ImageView) { cancelled.add(imageview) }
    }
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private val context get() = instrumentation.targetContext
    private lateinit var loader: Loader
    private var previous: IImageLoader? = null
    private fun main(block: () -> Unit) = instrumentation.runOnMainSync(block)
    private fun drain() = instrumentation.waitForIdleSync()
    private fun url() = "https://example.com/image-${UUID.randomUUID()}.png"
    private fun size(value: Float) = MLSize(value, TypedValue.COMPLEX_UNIT_DIP)
    private fun image(src: String) = CustomImageView(size(160f), size(90f), size(0f), src, "Image description")
    private fun drawable(color: Int): BitmapDrawable = BitmapDrawable(context.resources, Bitmap.createBitmap(80, 40, Bitmap.Config.ARGB_8888).apply { eraseColor(color) })
    private fun build(source: String) = requireNotNull(MarklineEngine.buildDocument(MarklineParam(source, size(200f), size(16f))))
    private fun images(root: View): List<RetryImageLayout> = when (root) {
        is RetryImageLayout -> listOf(root)
        is ViewGroup -> (0 until root.childCount).flatMap { images(root.getChildAt(it)) }
        else -> emptyList()
    }
    private fun paint(view: MarklineView, document: MarklineDocument) {
        val width = (200 * screenDensity).toInt()
        val height = (document.getHeight() * screenDensity).toInt().coerceAtLeast(1)
        view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
        view.layout(0, 0, width, height)
        val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
        view.draw(Canvas(bitmap))
        bitmap.recycle()
    }

    @Before fun setUp() {
        MarklineEngine.init(context.applicationContext as Application)
        previous = MarklineEngine.getImageLoader()
        loader = Loader()
        MarklineEngine.registerImageLoader(loader)
    }
    @After fun tearDown() {
        val old = previous
        if (old != null) MarklineEngine.registerImageLoader(old)
        else MarklineEngine::class.java.getDeclaredField("imageLoaderFactory").let { it.isAccessible = true; it.set(null, null) }
    }

    @Test fun nestedImageGeometryAndMountedViewsFitTheAvailableWidth() {
        for (width in listOf(160f, 320f)) for (small in listOf(false, true)) {
            val source = "## 二级引用\n\n> > 再增加一层缩进：\n> >\n> > <img src=\"${url()}\" width=\"${if (small) 90 else 960}\" height=\"${if (small) 60 else 640}\" alt=\"嵌套图片\">\n\n后面的正文。"
            val style = MarklineStyle(quoteLeftRuleWidth = 4.0, quoteContentInsets = MarklineInsets(left = 8.0))
            requireNotNull(MarklineEngine.buildDocument(MarklineParam(source, size(width), size(16f), layoutStyle = style))).use { document ->
                val image = document.getAccessibilityNodes().single { it.role == MarklineAccessibilityRole.IMAGE }
                val expectedWidth = if (small) 90.0 else width - 24.0
                assertEquals(24.0, image.x.toDouble(), 0.01)
                assertEquals(expectedWidth, image.width.toDouble(), 0.01)
                assertEquals(expectedWidth * 2 / 3, image.height.toDouble(), 0.01)
                lateinit var view: MarklineView
                lateinit var host: RetryImageLayout
                main {
                    view = MarklineView(context)
                    view.mountDocument(document)
                    val pixelsWide = kotlin.math.ceil(width * screenDensity.toDouble()).toInt()
                    val pixelsHigh = kotlin.math.ceil(document.getHeight() * screenDensity.toDouble()).toInt()
                    view.measure(View.MeasureSpec.makeMeasureSpec(pixelsWide, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(pixelsHigh, View.MeasureSpec.EXACTLY))
                    view.layout(0, 0, pixelsWide, pixelsHigh)
                    val bitmap = Bitmap.createBitmap(pixelsWide, pixelsHigh, Bitmap.Config.ARGB_8888)
                    try { view.draw(Canvas(bitmap)) } finally { bitmap.recycle() }
                    host = (0 until view.childCount).map { view.getChildAt(it) }.filterIsInstance<RetryImageLayout>().single()
                    assertEquals(kotlin.math.ceil(expectedWidth * screenDensity).toInt(), host.layoutParams.width)
                    assertEquals(kotlin.math.ceil(expectedWidth * 2 / 3 * screenDensity).toInt(), host.layoutParams.height)
                    assertTrue(host.translationX + host.layoutParams.width <= view.width + 1f)
                    val request = loader.requests.last()
                    request.receiver.setImageDrawable(drawable(Color.GREEN))
                    request.callback.onLoadSuccess()
                }
                drain()
                main {
                    assertNotNull(host.imageView.drawable)
                    assertEquals(RetryImageLayout.LoadState.Loaded, host.loadState)
                    view.release()
                }
            }
        }
    }

    @Test fun unchangedImageKeepsItsRequestAcrossDocumentBindings() {
        for (nested in listOf(false, true)) {
            val imageSource = "![Description](${url()})"
            val source = (if (nested) "| Image |\n| --- |\n| $imageSource |" else imageSource) + "\n\nFirst paragraph"
            val first = build(source)
            val next = build(source + " grows")
            val baseline = loader.requests.size
            lateinit var view: MarklineView
            try {
                main {
                    view = MarklineView(context)
                    view.mountDocument(first)
                    paint(view, first)
                    val request = loader.requests.last()
                    view.mountDocument(next)
                    paint(view, next)
                    assertEquals(baseline + 1, loader.requests.size)
                    assertFalse(loader.cancelled.contains(request.receiver))
                    request.receiver.setImageDrawable(drawable(Color.GREEN))
                    request.callback.onLoadSuccess()
                }
                drain()
                main {
                    view.mountDocument(next)
                    paint(view, next)
                    val image = images(view).single()
                    assertNotNull(image.imageView.drawable)
                    assertEquals(baseline + 1, loader.requests.size)
                    view.release()
                }
            } finally { first.close(); next.close() }
        }
    }

    @Test fun imagesInListsAndRightToLeftQuotesStayInsideTheDocumentAfterRebuild() {
        for (prefix in listOf("- ", "> > ")) {
            val widths = mutableListOf<Float>()
            for (width in listOf(320f, 160f, 320f)) {
                val source = prefix + "<img src=\"${url()}\" width=\"960\" height=\"640\" alt=\"image\">"
                val param = MarklineParam(source, size(width), size(16f), enableSemanticContentRightToLeft = true)
                requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
                    val image = document.getAccessibilityNodes().single { it.role == MarklineAccessibilityRole.IMAGE }
                    assertTrue(image.x >= -0.01f)
                    assertTrue(image.x + image.width <= width + 0.01f)
                    assertEquals(image.width.toDouble() * 2 / 3, image.height.toDouble(), 0.01)
                    widths.add(image.width)
                }
            }
            assertEquals(widths.first(), widths.last(), 0.01f)
            assertTrue(widths[1] < widths[0])
        }
    }

    @Test fun isolatedReceiverAndBackgroundCompletionAcceptOnlyOneTerminalResult() {
        val owner = image(url())
        lateinit var host: RetryImageLayout
        main { host = owner.getAndroidView(context) as RetryImageLayout; assertEquals(RetryImageLayout.LoadState.Loading, host.loadState) }
        val request = loader.requests.single()
        assertNotSame(host.imageView, request.receiver)
        assertTrue(request.receiver.width > 0 && request.receiver.height > 0)
        assertNotNull(request.receiver.layoutParams)
        main { request.receiver.setImageDrawable(drawable(Color.GREEN)) }
        Thread { request.callback.onLoadSuccess(80, 40); request.callback.onLoadFailed() }.apply { start(); join() }
        drain()
        main {
            assertNotNull(host.imageView.drawable)
            assertEquals(RetryImageLayout.LoadState.Loaded, host.loadState)
            assertEquals(View.GONE, host.findViewById<View>(R.id.markline_image_progress).visibility)
            assertEquals(View.GONE, host.findViewById<View>(R.id.markline_image_retry_tv).visibility)
            RetryImageLayout.cancelRequestsIn(host)
        }
    }

    @Test fun retryUsesNewLoaderButCancelsTheOriginalReceiverAndIgnoresLateWrites() {
        val owner = image(url())
        lateinit var host: RetryImageLayout
        main { host = owner.getAndroidView(context) as RetryImageLayout }
        val old = loader.requests.single()
        old.callback.onLoadFailed()
        drain()
        val next = Loader()
        main {
            val retry = host.findViewById<TextView>(R.id.markline_image_retry_tv)
            assertEquals(View.VISIBLE, retry.visibility)
            assertTrue(retry.text.contains("Image description"))
            MarklineEngine.registerImageLoader(next)
            retry.performClick(); retry.performClick()
            assertEquals(1, next.requests.size)
            assertTrue(loader.cancelled.contains(old.receiver))
            old.receiver.setImageDrawable(drawable(Color.RED))
        }
        old.callback.onLoadSuccess(999, 999)
        drain()
        main { assertNull(host.imageView.drawable); assertEquals(RetryImageLayout.LoadState.Loading, host.loadState) }
        main { next.requests.single().receiver.setImageDrawable(drawable(Color.GREEN)) }
        next.requests.single().callback.onLoadSuccess()
        drain()
        main { assertNotNull(host.imageView.drawable); RetryImageLayout.cancelRequestsIn(host) }
    }

    @Test fun cancellationRejectsDimensionsAndRemountRestartsTheRequest() {
        val src = url()
        val owner = image(src)
        lateinit var host: RetryImageLayout
        var notifications = 0
        val listener: (String) -> Unit = { if (it == src) notifications++ }
        MarklineEngine.addImageSizeListener(listener)
        try {
            main { host = owner.getAndroidView(context) as RetryImageLayout; RetryImageLayout.cancelRequestsIn(host) }
            val old = loader.requests.single()
            main { old.receiver.setImageDrawable(drawable(Color.RED)) }
            old.callback.onLoadSuccess(999, 999)
            drain()
            assertEquals(0, notifications)
            main { assertNull(host.imageView.drawable); owner.getAndroidView(context) }
            assertEquals(2, loader.requests.size)
            val current = loader.requests.last()
            main { current.receiver.setImageDrawable(drawable(Color.BLUE)) }
            current.callback.onLoadSuccess(80, 40)
            drain()
            assertEquals(1, notifications)
            main { RetryImageLayout.cancelRequestsIn(host) }
        } finally { MarklineEngine.removeImageSizeListener(listener) }
    }

    @Test fun documentReplacementAndReleaseCancelImagesEvenWithoutAWindow() {
        build("![Description](${url()})").use { original ->
            build("Replacement text").use { next ->
                main {
                    val view = MarklineView(context)
                    view.mountDocument(original)
                    paint(view, original)
                    assertTrue(loader.requests.isNotEmpty())
                    val request = loader.requests.last()
                    view.mountDocument(next)
                    assertTrue(loader.cancelled.contains(request.receiver))
                    view.mountDocument(original)
                    paint(view, original)
                    val resumed = loader.requests.last()
                    assertNotSame(request.receiver, resumed.receiver)
                    view.release()
                    assertTrue(loader.cancelled.contains(resumed.receiver))
                }
            }
        }
    }

    @Test fun loadedImageTapUsesThePublicImageEventPath() {
        build("![Description](${url()})").use { document ->
            lateinit var view: MarklineView
            var activations = 0
            main {
                view = MarklineView(context)
                view.setListener(object : MarklineViewListener {
                    override fun onEvent(view: MarklineView, event: MarklineEvent): MarklineEventDisposition {
                        if (event is MarklineActivateEvent && event.target.role == MarklineEventTargetRole.IMAGE) activations++
                        return MarklineEventDisposition.HANDLED
                    }
                })
                view.mountDocument(document)
                paint(view, document)
                loader.requests.last().receiver.setImageDrawable(drawable(Color.BLUE))
            }
            loader.requests.last().callback.onLoadSuccess(80, 40)
            drain()
            main {
                val down = MotionEvent.obtain(0, 0, MotionEvent.ACTION_DOWN, 40 * screenDensity, 20 * screenDensity, 0)
                val up = MotionEvent.obtain(0, 40, MotionEvent.ACTION_UP, 40 * screenDensity, 20 * screenDensity, 0)
                view.dispatchTouchEvent(down); view.dispatchTouchEvent(up)
                down.recycle(); up.recycle()
                assertEquals(1, activations)
                view.release()
            }
        }
    }

    @Test fun loaderExceptionsAndMissingDrawableBecomeRetryableFailures() {
        MarklineEngine.registerImageLoader(object : IImageLoader {
            override fun load(imageview: ImageView, url: String, callback: IImageLoader.ILoadResult?) { throw IllegalArgumentException("test loader failure") }
        })
        val owner = image(url())
        lateinit var host: RetryImageLayout
        main { host = owner.getAndroidView(context) as RetryImageLayout }
        drain()
        main {
            assertEquals(RetryImageLayout.LoadState.Failed, host.loadState)
            MarklineEngine.registerImageLoader(loader)
            host.findViewById<View>(R.id.markline_image_retry_tv).performClick()
        }
        loader.requests.single().callback.onLoadSuccess(80, 40)
        drain()
        main { assertEquals(RetryImageLayout.LoadState.Failed, host.loadState); RetryImageLayout.cancelRequestsIn(host) }
    }

    @Test fun loadedImageSurvivesHostDetachButExplicitReleaseCancelsItsLoader() {
        val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        val owner = image(url())
        lateinit var root: FrameLayout
        lateinit var container: MarklineView
        lateinit var host: RetryImageLayout
        main {
            root = FrameLayout(activity); container = MarklineView(activity)
            host = owner.getAndroidView(activity) as RetryImageLayout
            container.addView(host, FrameLayout.LayoutParams(160, 90))
            root.addView(container, FrameLayout.LayoutParams(200, 200)); activity.setContentView(root)
            loader.requests.last().let { it.receiver.setImageDrawable(drawable(Color.GREEN)); it.callback.onLoadSuccess() }
        }
        drain()
        val request = loader.requests.last()
        val count = loader.requests.size
        try {
            main {
                val loaded = host.imageView.drawable
                assertNotNull(loaded)
                repeat(3) {
                    root.removeView(container)
                    assertEquals(RetryImageLayout.LoadState.Loaded, host.loadState)
                    assertSame(loaded, host.imageView.drawable)
                    assertFalse(loader.cancelled.contains(request.receiver))
                    root.addView(container, FrameLayout.LayoutParams(200, 200))
                }
                assertEquals(count, loader.requests.size)
                container.release()
                assertTrue(loader.cancelled.contains(request.receiver))
                assertNull(host.imageView.drawable)
            }
        } finally { main { activity.finish() }; drain() }
    }

    @Test fun removingAnAncestorFromARealWindowCancelsAndReattachmentRestarts() {
        val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        val owner = image(url())
        lateinit var root: FrameLayout
        lateinit var host: RetryImageLayout
        main { root = FrameLayout(activity); host = owner.getAndroidView(activity) as RetryImageLayout; root.addView(host, FrameLayout.LayoutParams(160, 90)); activity.setContentView(root) }
        drain()
        val before = loader.requests.last()
        try {
            main { root.removeView(host); assertTrue(loader.cancelled.contains(before.receiver)); assertEquals(RetryImageLayout.LoadState.Cancelled, host.loadState); root.addView(host) }
            drain()
            assertNotSame(before.receiver, loader.requests.last().receiver)
        } finally { main { activity.finish() }; drain() }
    }

    @Test fun legacyLoaderWithoutCancellationSupportsCallbackBeforeDrawableAssignment() {
        var receiver: ImageView? = null
        var callback: IImageLoader.ILoadResult? = null
        MarklineEngine.registerImageLoader(object : IImageLoader {
            override fun load(imageview: ImageView, url: String, result: IImageLoader.ILoadResult?) {
                receiver = imageview; callback = result
                result?.onLoadSuccess(80, 40)
                imageview.setImageDrawable(drawable(Color.GREEN))
            }
        })
        val owner = image(url())
        lateinit var host: RetryImageLayout
        main { host = owner.getAndroidView(context) as RetryImageLayout }
        drain()
        main {
            assertEquals(RetryImageLayout.LoadState.Loaded, host.loadState)
            assertNotNull(host.imageView.drawable)
            RetryImageLayout.cancelRequestsIn(host)
            receiver?.setImageDrawable(drawable(Color.RED))
        }
        callback?.onLoadSuccess(999, 999)
        drain()
        main { assertNull(host.imageView.drawable); assertEquals(RetryImageLayout.LoadState.Cancelled, host.loadState) }
    }

    @Test fun concurrentRegistrationKeepsEachRequestsOriginalCancellationOwner() {
        val first = Loader()
        val second = Loader()
        MarklineEngine.registerImageLoader(first)
        val running = AtomicBoolean(true)
        val worker = Thread { while (running.get()) { MarklineEngine.registerImageLoader(first); MarklineEngine.registerImageLoader(second) } }
        worker.start()
        try {
            main { repeat(50) { val owner = image(url()); val host = owner.getAndroidView(context); RetryImageLayout.cancelRequestsIn(host) } }
        } finally { running.set(false); worker.join(5000) }
        assertFalse(worker.isAlive)
        assertEquals(50, first.requests.size + second.requests.size)
        assertEquals(first.requests.map { it.receiver }, first.cancelled)
        assertEquals(second.requests.map { it.receiver }, second.cancelled)
    }

    @Test fun failureRetryControlDoesNotSelectNearbyCaptionOrActivateTheImage() {
        val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        build("![Description](${url()}) Caption text.").use { document ->
            lateinit var view: MarklineView
            var activations = 0
            main {
                view = MarklineView(activity)
                view.setListener(object : MarklineViewListener {
                    override fun onEvent(view: MarklineView, event: MarklineEvent): MarklineEventDisposition {
                        if (event is MarklineActivateEvent) activations++
                        return MarklineEventDisposition.CONTINUE
                    }
                })
                activity.setContentView(FrameLayout(activity).apply { addView(view, FrameLayout.LayoutParams((200 * screenDensity).toInt(), FrameLayout.LayoutParams.WRAP_CONTENT)) })
                view.mountDocument(document)
            }
            main {}
            main { paint(view, document) }
            loader.requests.last().callback.onLoadFailed()
            main {}
            var x = 0f; var y = 0f
            fun touch(action: Int, down: Long) = main {
                val event = MotionEvent.obtain(down, SystemClock.uptimeMillis(), action, x, y, 0)
                view.dispatchTouchEvent(event); event.recycle()
            }
            try {
                main {
                    val image = (0 until view.childCount).map { view.getChildAt(it) }.filterIsInstance<RetryImageLayout>().single()
                    assertEquals(RetryImageLayout.LoadState.Failed, image.loadState)
                    x = image.x + image.width / 2f; y = image.y + image.height - 2f
                }
                val start = SystemClock.uptimeMillis()
                touch(MotionEvent.ACTION_DOWN, start)
                Thread.sleep(ViewConfiguration.getLongPressTimeout().toLong() + 150)
                main { assertEquals("", view.selectedText) }
                touch(MotionEvent.ACTION_CANCEL, start)
                val tap = SystemClock.uptimeMillis()
                touch(MotionEvent.ACTION_DOWN, tap); touch(MotionEvent.ACTION_UP, tap)
                main {}
                assertEquals(2, loader.requests.size)
                assertEquals(0, activations)
            } finally { main { view.release(); activity.finish() }; drain() }
        }
    }
}
