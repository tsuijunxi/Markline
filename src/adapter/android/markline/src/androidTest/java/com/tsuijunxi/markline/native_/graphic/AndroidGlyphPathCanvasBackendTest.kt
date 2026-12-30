//
//  AndroidGlyphPathCanvasBackendTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.RectF
import android.os.Build
import android.text.TextPaint
import android.util.Log
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.native_.utils.screenDensity
import android.app.Application
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.Assume.assumeTrue
import org.junit.runner.RunWith
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.io.FileOutputStream
import java.nio.ByteBuffer
import java.security.MessageDigest
import java.util.concurrent.CountDownLatch
import java.util.concurrent.atomic.AtomicBoolean

@RunWith(AndroidJUnit4::class)
class AndroidGlyphPathCanvasBackendTest {
    @Test
    fun softwareTransactionsDetachOnlyTheStagingCanvas() {
        val target = Bitmap.createBitmap(32, 32, Bitmap.Config.ARGB_8888)
        val host = Canvas(target)
        val graphics = Graphics2D(InstrumentationRegistry.getInstrumentation().targetContext, host)
        val field = Graphics2D::class.java.getDeclaredField("textTransactionCanvas").apply { isAccessible = true }
        try {
            for (commit in listOf(true, false)) {
                assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
                val staging = field.get(graphics) as Canvas
                staging.drawColor(if (commit) Color.BLUE else Color.RED)
                if (commit) {
                    assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
                } else {
                    graphics.discardTextRenderTransaction()
                }
                assertEquals(0, staging.width)
                assertEquals(32, host.width)
                assertEquals(Color.BLUE, target.getPixel(1, 1))
            }
        } finally {
            graphics.releaseCommittedTextBitmap()
            target.recycle()
        }
    }

    @Test
    fun discardedHardwareDisplayListMustBeRecordedAgainEvenWhenContentIsUnchanged() {
        assumeTrue(Build.VERSION.SDK_INT >= 29)
        val hostNode = android.graphics.RenderNode("return-to-window regression")
        val host = hostNode.beginRecording(100, 200)
        val transaction = AndroidTextRenderNodeTransaction()
        val bounds = android.graphics.Rect(0, 0, 100, 200)
        val matrix = android.graphics.Matrix()
        try {
            transaction.begin(host, bounds, matrix, false).drawColor(Color.RED)
            transaction.commit(host)
            val field = AndroidTextRenderNodeTransaction::class.java.getDeclaredField("committed").apply { isAccessible = true }
            val cached = field.get(transaction) as android.graphics.RenderNode
            // HWUI can discard GPU display lists while an Activity is stopped.
            cached.discardDisplayList()
            assertTrue(!cached.hasDisplayList())
            val recording = transaction.begin(host, bounds, matrix, true)
            assertTrue("lost display lists must not produce an empty paint clip", !recording.clipBounds.isEmpty)
            recording.drawColor(Color.RED)
            transaction.commit(host)
            assertTrue((field.get(transaction) as android.graphics.RenderNode).hasDisplayList())
        } finally {
            transaction.discard()
            transaction.releaseCommitted()
            hostNode.endRecording()
            hostNode.discardDisplayList()
        }
    }

    @Test
    fun hardwarePixelsPreserveRollbackAndClearRemovedStreamingContent() {
        assumeTrue(Build.VERSION.SDK_INT >= 29)
        val hostNode = android.graphics.RenderNode("pixel test host").apply { setPosition(0, 0, 100, 200) }
        val reader = android.media.ImageReader.newInstance(100, 200, android.graphics.PixelFormat.RGBA_8888, 2,
            android.hardware.HardwareBuffer.USAGE_GPU_SAMPLED_IMAGE or android.hardware.HardwareBuffer.USAGE_GPU_COLOR_OUTPUT)
        val renderer = android.graphics.HardwareRenderer().apply { setSurface(reader.surface); setContentRoot(hostNode) }
        val graphics = Graphics2D(InstrumentationRegistry.getInstrumentation().targetContext)
        fun snapshot(draw: () -> Unit): Bitmap {
            val host = hostNode.beginRecording(100, 200)
            host.drawColor(Color.WHITE)
            graphics.setCanvas(host)
            try { draw() } finally { hostNode.endRecording() }
            renderer.createRenderRequest().setWaitForPresent(true).syncAndDraw()
            val deadline = android.os.SystemClock.uptimeMillis() + 2000
            var image = reader.acquireLatestImage()
            while (image == null && android.os.SystemClock.uptimeMillis() < deadline) {
                android.os.SystemClock.sleep(10)
                image = reader.acquireLatestImage()
            }
            val acquired = requireNotNull(image)
            try {
                val buffer = requireNotNull(acquired.hardwareBuffer)
                try {
                    val hardware = requireNotNull(Bitmap.wrapHardwareBuffer(buffer, android.graphics.ColorSpace.get(android.graphics.ColorSpace.Named.SRGB)))
                    try { return requireNotNull(hardware.copy(Bitmap.Config.ARGB_8888, false)) }
                    finally { hardware.recycle() }
                } finally { buffer.close() }
            } finally { acquired.close() }
        }
        try {
            snapshot {
                graphics.invalidateTextRender()
                assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
                graphics.setColor(Color.RED)
                graphics.record(10, null, floatArrayOf(0f, 0f, 100f, 200f))
                assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            }.let { bitmap -> try { assertEquals(Color.RED, bitmap.getPixel(50, 50)) } finally { bitmap.recycle() } }
            snapshot {
                assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
                assertEquals(0.0, graphics.getTextRenderClip()[2], 0.0)
                graphics.discardTextRenderTransaction()
                assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
                assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            }.let { bitmap -> try { assertEquals(Color.RED, bitmap.getPixel(50, 50)) } finally { bitmap.recycle() } }
            snapshot {
                graphics.invalidateTextRender(RectF(0f, 0f, 100f, 200f))
                assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
                graphics.setColor(Color.BLUE)
                graphics.record(10, null, floatArrayOf(0f, 100f, 100f, 100f))
                graphics.discardTextRenderTransaction() // Failed candidate must not poison the next revision.
                assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
                graphics.record(10, null, floatArrayOf(0f, 100f, 100f, 100f))
                assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            }.let { bitmap ->
                try {
                    assertEquals("Removed content must leave no old red pixels", Color.WHITE, bitmap.getPixel(50, 50))
                    assertEquals(Color.BLUE, bitmap.getPixel(50, 150))
                } finally { bitmap.recycle() }
            }
        } finally {
            graphics.discardTextRenderTransaction()
            graphics.releaseCommittedTextBitmap()
            renderer.destroy()
            reader.close()
            hostNode.discardDisplayList()
        }
    }

    @Test
    fun hardwareTransactionDiscardsFailuresAndReusesOnlyCommittedContent() {
        assumeTrue(Build.VERSION.SDK_INT >= 29)
        val hostNode = android.graphics.RenderNode("transaction test host")
        val host = hostNode.beginRecording(100, 200)
        val graphics = Graphics2D(InstrumentationRegistry.getInstrumentation().targetContext, host)
        try {
            assertTrue(host.isHardwareAccelerated)
            graphics.invalidateTextRender()
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertEquals(Graphics2D.TEXT_TRANSACTION_ALREADY_ACTIVE, graphics.beginTextRenderTransaction())
            graphics.setColor(Color.RED)
            graphics.record(10, null, floatArrayOf(0f, 0f, 100f, 200f))
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertEquals(0.0, graphics.getTextRenderClip()[2], 0.0)
            graphics.releaseCommittedTextBitmap() // A live borrow remains valid until commit.
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())

            graphics.invalidateTextRender(RectF(0f, 100f, 100f, 200f))
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            // Changed hardware revisions re-record the complete viewport, not a list chain.
            assertEquals(200.0, graphics.getTextRenderClip()[3], 0.0)
            graphics.record(10, null, floatArrayOf(0f, 100f, 100f, 100f))
            graphics.discardTextRenderTransaction()
            graphics.discardTextRenderTransaction()
            assertEquals(Graphics2D.TEXT_TRANSACTION_NOT_ACTIVE, graphics.commitTextRenderTransaction())
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertEquals(200.0, graphics.getTextRenderClip()[3], 0.0)
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
        } finally {
            graphics.discardTextRenderTransaction()
            graphics.releaseCommittedTextBitmap()
            hostNode.endRecording()
            hostNode.discardDisplayList()
        }
    }

    @Test
    fun hardwareTransactionInvalidatesForTransformAndCanvasBackendChanges() {
        assumeTrue(Build.VERSION.SDK_INT >= 29)
        val hostNode = android.graphics.RenderNode("transform test host")
        val host = hostNode.beginRecording(100, 200)
        val graphics = Graphics2D(InstrumentationRegistry.getInstrumentation().targetContext, host)
        val target = Bitmap.createBitmap(100, 200, Bitmap.Config.ARGB_8888)
        try {
            graphics.invalidateTextRender()
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            host.translate(0f, -50f)
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertTrue(graphics.getTextRenderClip()[3] > 0.0)
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            host.translate(0f, 50f)
            graphics.setCanvas(Canvas(target))
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            graphics.setColor(Color.BLUE)
            graphics.record(10, null, floatArrayOf(0f, 0f, 100f, 200f))
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            assertEquals(Color.BLUE, target.getPixel(50, 100))
            graphics.setCanvas(host)
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertTrue(graphics.getTextRenderClip()[3] > 0.0)
            // Losing the hardware canvas at commit fails without publishing partial pixels.
            graphics.setCanvas(Canvas(target))
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMIT_FAILED, graphics.commitTextRenderTransaction())
            assertEquals(Color.BLUE, target.getPixel(50, 100))
        } finally {
            graphics.discardTextRenderTransaction()
            graphics.releaseCommittedTextBitmap()
            hostNode.endRecording()
            hostNode.discardDisplayList()
            target.recycle()
        }
    }

    @Test
    fun nativePaintingPreservesAllColorBitsAndAlpha() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(context)
        val colors = intArrayOf(0x00123456, 0x80123456.toInt(), 0x7f123457, 0xff123456.toInt(), Color.BLACK, Color.WHITE)
        for (color in colors) {
            val param = MarklineParam("---", MLSize(64f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), foregroundColor = color)
            requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
                val width = kotlin.math.ceil(64 * screenDensity.toDouble()).toInt()
                val height = kotlin.math.ceil(document.getHeight() * screenDensity.toDouble()).toInt().coerceAtLeast(1)
                val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
                val canvas = Canvas(bitmap).apply { scale(screenDensity, screenDensity) }
                val graphics = Graphics2D(context, canvas)
                try {
                    instrumentation.runOnMainSync { assertTrue(document.paintFullPlan(graphics, 0, 0)) }
                    assertEquals("ARGB must survive the native/Java round trip", color, graphics.getColor())
                    val reference = Bitmap.createBitmap(1, 1, Bitmap.Config.ARGB_8888)
                    try {
                        Canvas(reference).drawColor(color)
                        val expected = reference.getPixel(0, 0)
                        assertEquals("rule alpha must reach the canvas", expected, bitmap.getPixel(width / 2, (8.5 * screenDensity).toInt()))
                    } finally { reference.recycle() }
                } finally {
                    graphics.releaseCommittedTextBitmap()
                    bitmap.recycle()
                }
            }
        }
    }

    @Test
    fun transactionAllocatesOnlyClippedViewportOfTallDocument() {
        val target = Bitmap.createBitmap(128, 20000, Bitmap.Config.ARGB_8888)
        val host = Canvas(target)
        host.clipRect(32, 15000, 96, 15064)
        var allocatedWidth = 0
        var allocatedHeight = 0
        val backend = object : AndroidTextRenderTransactionBackend {
            override fun acquire(pool: AndroidTextRenderBitmapPool, width: Int, height: Int): AndroidTextRenderBitmapPool.AcquireResult {
                allocatedWidth = width
                allocatedHeight = height
                return pool.acquire(width, height)
            }
            override fun commit(host: Canvas, bitmap: Bitmap, originX: Int, originY: Int) {
                AndroidDefaultTextRenderTransactionBackend.commit(host, bitmap, originX, originY)
            }
        }
        val graphics = Graphics2D(InstrumentationRegistry.getInstrumentation().targetContext, host, backend)
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        assertEquals(64, allocatedWidth)
        assertEquals(64, allocatedHeight)
        graphics.setColor(Color.RED)
        graphics.record(10, null, floatArrayOf(32f, 15000f, 64f, 64f))
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
        assertEquals(Color.RED, target.getPixel(64, 15032))
        assertEquals(Color.TRANSPARENT, target.getPixel(64, 14999))
        graphics.releaseCommittedTextBitmap()
        target.recycle()
    }

    @Test
    fun dirtyTransactionRetainsStablePixelsAndClearsRemovedContent() {
        val target = Bitmap.createBitmap(100, 100, Bitmap.Config.ARGB_8888)
        val graphics = Graphics2D(InstrumentationRegistry.getInstrumentation().targetContext, Canvas(target))
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        graphics.setColor(Color.RED)
        graphics.record(10, null, floatArrayOf(0f, 0f, 100f, 100f))
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())

        // Several publications may arrive before the next draw.
        graphics.invalidateTextRender(RectF(0f, 50f, 100f, 75f))
        graphics.invalidateTextRender(RectF(0f, 75f, 100f, 100f))
        target.eraseColor(Color.TRANSPARENT)
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        graphics.setColor(Color.BLUE)
        graphics.record(10, null, floatArrayOf(0f, 50f, 100f, 25f))
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
        assertEquals(Color.RED, target.getPixel(50, 25))
        assertEquals(Color.BLUE, target.getPixel(50, 60))
        assertEquals(Color.TRANSPARENT, target.getPixel(50, 90))

        graphics.invalidateTextRender(RectF(0f, 1000f, 100f, 1100f))
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        assertTrue(graphics.getTextRenderClip()[2] == 0.0)
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
        graphics.releaseCommittedTextBitmap()
        target.recycle()
    }

    @Test
    fun viewportOrTransformChangeDiscardsCachedPixels() {
        val target = Bitmap.createBitmap(100, 200, Bitmap.Config.ARGB_8888)
        val host = Canvas(target)
        val saved = host.save()
        host.clipRect(0, 0, 100, 100)
        val graphics = Graphics2D(InstrumentationRegistry.getInstrumentation().targetContext, host)
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        graphics.setColor(Color.RED)
        graphics.record(10, null, floatArrayOf(0f, 0f, 100f, 100f))
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
        host.restoreToCount(saved)
        host.clipRect(0, 100, 100, 200)
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        assertEquals(100.0, graphics.getTextRenderClip()[1], 0.0)
        assertEquals(100.0, graphics.getTextRenderClip()[3], 0.0)
        graphics.discardTextRenderTransaction()
        graphics.releaseCommittedTextBitmap()
        target.recycle()
    }

    @Test
    fun malformedRecordedCommandsAreIgnoredAtThePlatformBoundary() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val graphics = Graphics2D(context, Canvas(Bitmap.createBitmap(8, 8, Bitmap.Config.ARGB_8888)))

        graphics.record(0, null, null)
        graphics.record(0, "not-a-font", null)
        graphics.record(1, null, null)
        graphics.record(7, "text", floatArrayOf(1f))
        graphics.record(10, null, floatArrayOf(0f, 0f, Float.NaN, 1f))
        graphics.record(11, null, FloatArray(5))
    }

    @Test
    fun fillsRetainedGlyphPathIntoBitmap() {
        val bitmap = Bitmap.createBitmap(64, 64, Bitmap.Config.ARGB_8888)
        val graphics = Graphics2D(InstrumentationRegistry.getInstrumentation().targetContext, Canvas(bitmap))
        val status = graphics.drawGlyphPathCommands(intArrayOf(0, 1, 1, 4), floatArrayOf(8f, 56f, 32f, 8f, 56f, 56f))
        assertEquals(Graphics2D.GLYPH_PATH_DRAWN, status)
        assertTrue(bitmap.getPixel(32, 32) ushr 24 != 0)
    }

    @Test
    fun rejectsMissingCanvasAndMalformedCommands() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        assertEquals(Graphics2D.GLYPH_PATH_CANVAS_UNAVAILABLE, Graphics2D(context).drawGlyphPathCommands(intArrayOf(0), floatArrayOf(1f, 2f)))
        assertEquals(Graphics2D.GLYPH_PATH_INVALID_COMMANDS,
            Graphics2D(context, Canvas(Bitmap.createBitmap(8, 8, Bitmap.Config.ARGB_8888)))
                .drawGlyphPathCommands(intArrayOf(3), floatArrayOf(1f, 2f)))
    }

    @Test
    fun textRenderTransactionCommitsOrDiscardsWholeFrame() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val committed = Bitmap.createBitmap(64, 64, Bitmap.Config.ARGB_8888)
        val graphics = Graphics2D(context, Canvas(committed))
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        assertEquals(Graphics2D.GLYPH_PATH_DRAWN, graphics.drawGlyphPathCommands(intArrayOf(0, 1, 1, 4), floatArrayOf(8f, 56f, 32f, 8f, 56f, 56f)))
        assertEquals(0, committed.getPixel(32, 32))
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
        assertTrue(committed.getPixel(32, 32) ushr 24 != 0)

        val discarded = Bitmap.createBitmap(64, 64, Bitmap.Config.ARGB_8888)
        val discardedGraphics = Graphics2D(context, Canvas(discarded))
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, discardedGraphics.beginTextRenderTransaction())
        assertEquals(Graphics2D.GLYPH_PATH_DRAWN, discardedGraphics.drawGlyphPathCommands(intArrayOf(0, 1, 1, 4), floatArrayOf(8f, 56f, 32f, 8f, 56f, 56f)))
        discardedGraphics.discardTextRenderTransaction()
        assertEquals(0, discarded.getPixel(32, 32))
    }

    @Test
    fun textRenderBitmapPoolReusesWithinBudgetAndRejectsBeforeAllocation() {
        val pool = AndroidTextRenderBitmapPool(maxBytes = 4096, maxEntries = 1)
        val first = pool.acquire(16, 16)
        assertEquals(AndroidTextRenderBitmapPool.STATUS_READY, first.status)
        assertTrue(!first.reused)
        pool.release(first.bitmap)
        assertEquals(1, pool.retainedEntryCount())
        assertEquals(1024L, pool.retainedByteCount())

        val second = pool.acquire(16, 16)
        assertEquals(AndroidTextRenderBitmapPool.STATUS_READY, second.status)
        assertTrue(second.reused)
        assertTrue(first.bitmap === second.bitmap)
        pool.release(second.bitmap)

        val rejected = pool.acquire(64, 64)
        assertEquals(AndroidTextRenderBitmapPool.STATUS_BUDGET_EXCEEDED, rejected.status)
        assertEquals(null, rejected.bitmap)

        val applied = Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy(Long.MAX_VALUE, Int.MAX_VALUE))
        assertEquals(AndroidTextRenderBitmapPool.HARD_MAX_BYTES, applied.maxBytes)
        assertEquals(AndroidTextRenderBitmapPool.HARD_MAX_ENTRIES, applied.maxEntries)
        Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy())
    }

    @Test
    fun memoryTrimDropsIdleImagesAndPreservesAcquiredAndCommittedImages() {
        val pool = AndroidTextRenderBitmapPool(4096, 2)
        val active = pool.acquire(16, 16).bitmap!!
        val idle = pool.acquire(16, 16).bitmap!!
        pool.release(idle)
        pool.trim()
        assertTrue(idle.isRecycled && !active.isRecycled)
        assertEquals(0, pool.retainedEntryCount())
        assertEquals(0L, pool.retainedByteCount())
        pool.release(active)
        pool.trim()
        assertTrue(active.isRecycled)

        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val app = instrumentation.targetContext.applicationContext as android.app.Application
        MarklineEngine.init(app)
        val bitmap = Bitmap.createBitmap(32, 32, Bitmap.Config.ARGB_8888)
        var acquisitions = 0
        var committed: Bitmap? = null
        val backend = object : AndroidTextRenderTransactionBackend {
            override fun acquire(pool: AndroidTextRenderBitmapPool, width: Int, height: Int): AndroidTextRenderBitmapPool.AcquireResult {
                acquisitions++
                return pool.acquire(width, height)
            }
            override fun commit(host: Canvas, image: Bitmap, originX: Int, originY: Int) { committed = image }
        }
        val graphics = Graphics2D(app, Canvas(bitmap), backend)
        graphics.invalidateTextRender()
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
        val first = committed!!
        instrumentation.runOnMainSync { app.onTrimMemory(android.content.ComponentCallbacks2.TRIM_MEMORY_RUNNING_LOW) }
        assertTrue(!first.isRecycled)
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
        assertEquals(1, acquisitions) // trim did not replace the pool or invalidate its active image
        graphics.releaseCommittedTextBitmap()
        instrumentation.runOnMainSync { app.onLowMemory() }
        assertTrue(first.isRecycled)
    }

    @Test
    fun bitmapPoolAndPolicyReplacementSurviveConcurrentLifecycleChurn() {
        val failed = AtomicBoolean(false)
        val start = CountDownLatch(1)
        val done = CountDownLatch(5)
        repeat(4) {
            Thread {
                start.await()
                repeat(100) {
                    val pool = AndroidTextRenderBitmapPool(64 * 1024, 2)
                    val acquired = pool.acquire(32, 32)
                    val bitmap = acquired.bitmap
                    if (acquired.status != AndroidTextRenderBitmapPool.STATUS_READY || bitmap == null || bitmap.isRecycled) failed.set(true)
                    pool.release(bitmap)
                    val reused = pool.acquire(32, 32)
                    if (!reused.reused || reused.bitmap == null || reused.bitmap!!.isRecycled) failed.set(true)
                    pool.release(reused.bitmap)
                    pool.trim()
                    if (pool.retainedByteCount() != 0L) failed.set(true)
                }
                done.countDown()
            }.start()
        }
        Thread {
            start.await()
            repeat(200) { index ->
                Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy(1024L * (1 + index % 64), index % 3))
            }
            done.countDown()
        }.start()
        start.countDown()
        done.await()
        Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy())
        assertTrue(!failed.get())
    }

    @Test
    fun unchangedDamageReusesCommittedBitmapWithoutAllocationOrEarlyRelease() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val target = Bitmap.createBitmap(32, 32, Bitmap.Config.ARGB_8888)
        var acquisitions = 0
        var failCommit = false
        var retained: Bitmap? = null
        val backend = object : AndroidTextRenderTransactionBackend {
            override fun acquire(pool: AndroidTextRenderBitmapPool, width: Int, height: Int): AndroidTextRenderBitmapPool.AcquireResult {
                acquisitions++
                return pool.acquire(width, height)
            }
            override fun commit(host: Canvas, bitmap: Bitmap, originX: Int, originY: Int) {
                if (failCommit) throw IllegalStateException("injected")
                retained = bitmap
                host.drawBitmap(bitmap, originX.toFloat(), originY.toFloat(), null)
            }
        }
        Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy(maxEntries = 0))
        try {
            val graphics = Graphics2D(context, Canvas(target), backend)
            graphics.invalidateTextRender()
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            graphics.setColor(android.graphics.Color.BLACK)
            assertEquals(Graphics2D.GLYPH_PATH_DRAWN, graphics.drawGlyphPathCommands(intArrayOf(0, 1, 1, 4), floatArrayOf(4f, 28f, 16f, 4f, 28f, 28f)))
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            val first = retained!!
            val pixels = IntArray(32 * 32)
            first.getPixels(pixels, 0, 32, 0, 0, 32, 32)
            repeat(3) {
                assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
                assertTrue(graphics.getTextRenderClip().all { it == 0.0 })
                assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
                assertTrue(retained === first && !first.isRecycled)
            }
            assertEquals(1, acquisitions)
            failCommit = true
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMIT_FAILED, graphics.commitTextRenderTransaction())
            assertTrue(!first.isRecycled)
            failCommit = false
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            val after = IntArray(32 * 32)
            first.getPixels(after, 0, 32, 0, 0, 32, 32)
            assertTrue(pixels.contentEquals(after))
            graphics.invalidateTextRender(android.graphics.RectF(0f, 0f, 16f, 16f))
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertEquals(2, acquisitions)
            graphics.discardTextRenderTransaction()
            graphics.invalidateTextRender() // unknown damage must leave the reuse path
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertEquals(3, acquisitions)
            graphics.discardTextRenderTransaction()
            assertTrue(!first.isRecycled)
            Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy(1, 0))
            assertEquals(Graphics2D.TEXT_TRANSACTION_BUDGET_EXCEEDED, graphics.beginTextRenderTransaction())
            assertTrue(!first.isRecycled)
            graphics.releaseCommittedTextBitmap()
            assertTrue(first.isRecycled)
        } finally {
            Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy())
        }
    }

    @Test
    fun releaseDuringUnchangedTransactionDefersRecyclingUntilDiscard() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val target = Bitmap.createBitmap(16, 16, Bitmap.Config.ARGB_8888)
        var committed: Bitmap? = null
        val backend = object : AndroidTextRenderTransactionBackend {
            override fun acquire(pool: AndroidTextRenderBitmapPool, width: Int, height: Int) = pool.acquire(width, height)
            override fun commit(host: Canvas, bitmap: Bitmap, originX: Int, originY: Int) { committed = bitmap }
        }
        Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy(maxEntries = 0))
        try {
            val graphics = Graphics2D(context, Canvas(target), backend)
            graphics.invalidateTextRender()
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            val first = committed!!
            assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
            graphics.releaseCommittedTextBitmap()
            assertTrue(!first.isRecycled)
            graphics.discardTextRenderTransaction()
            assertTrue(first.isRecycled)
        } finally {
            Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy())
        }
    }

    @Test
    fun injectedTransactionFailuresDiscardWithoutPartialCanvasCommit() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val target = Bitmap.createBitmap(32, 32, Bitmap.Config.ARGB_8888)
        val acquireFailure = object : AndroidTextRenderTransactionBackend {
            override fun acquire(pool: AndroidTextRenderBitmapPool, width: Int, height: Int): AndroidTextRenderBitmapPool.AcquireResult {
                throw IllegalStateException("injected")
            }
            override fun commit(host: Canvas, bitmap: Bitmap, originX: Int, originY: Int) = Unit
        }
        val failedBegin = Graphics2D(context, Canvas(target), acquireFailure)
        assertEquals(Graphics2D.TEXT_TRANSACTION_ALLOCATION_FAILED, failedBegin.beginTextRenderTransaction())
        assertEquals(Graphics2D.TEXT_TRANSACTION_NOT_ACTIVE, failedBegin.commitTextRenderTransaction())
        assertEquals(0, target.getPixel(16, 16))

        val commitFailure = object : AndroidTextRenderTransactionBackend {
            override fun acquire(pool: AndroidTextRenderBitmapPool, width: Int, height: Int) = pool.acquire(width, height)
            override fun commit(host: Canvas, bitmap: Bitmap, originX: Int, originY: Int) {
                throw IllegalStateException("injected")
            }
        }
        val failedCommit = Graphics2D(context, Canvas(target), commitFailure)
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, failedCommit.beginTextRenderTransaction())
        assertEquals(Graphics2D.GLYPH_PATH_DRAWN, failedCommit.drawGlyphPathCommands(intArrayOf(0, 1, 1, 4), floatArrayOf(4f, 28f, 16f, 4f, 28f, 28f)))
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMIT_FAILED, failedCommit.commitTextRenderTransaction())
        assertEquals(Graphics2D.TEXT_TRANSACTION_NOT_ACTIVE, failedCommit.commitTextRenderTransaction())
        assertEquals(0, target.getPixel(16, 16))

        Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy(1, 0))
        val budget = Graphics2D(context, Canvas(target))
        assertEquals(Graphics2D.TEXT_TRANSACTION_BUDGET_EXCEEDED, budget.beginTextRenderTransaction())
        assertEquals(Graphics2D.TEXT_TRANSACTION_NOT_ACTIVE, budget.commitTextRenderTransaction())
        Graphics2D.configureTextRenderMemoryPolicy(AndroidTextRenderMemoryPolicy())
    }

    @Test
    fun retainedFontRegistryFencesStableIdentityByGeneration() {
        val registry = AndroidRetainedGlyphFontRegistry()
        val first = Any()
        assertTrue(registry.publish(11, mapOf("font:stable" to first)))
        assertTrue(registry.resolve("font:stable", 11) === first)
        assertEquals(null, registry.resolve("font:stable", 12))
        assertEquals(null, registry.resolve("font:missing", 11))
        assertTrue(!registry.publish(11, mapOf("font:new" to Any())))
        assertEquals(11L, registry.generation())
        assertEquals(1, registry.size())
    }

    @Test
    fun realFontShapesAndDrawsRetainedGlyphIntoCommittedBitmap() {
        assumeTrue(Build.VERSION.SDK_INT >= 31)
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as android.app.Application
        MarklineEngine.init(application)
        val generation = maxOf(1001L, AndroidFontCatalogHost.generation() + 1)
        assertTrue(AndroidFontCatalogHost.install(AndroidFontCatalogManifest(
            generation,
            listOf(AndroidFontFaceManifest("Fixture", "test.ttf", defaultSans = true))
        )))
        val stableId = AndroidFontCatalogHost.stableFontId("test.ttf")
        assertTrue(!stableId.isNullOrBlank())
        val glyphId = AndroidFontCatalogHost.shapeFirstGlyph("test.ttf", "A")
        assertTrue(glyphId > 0)

        val bitmap = Bitmap.createBitmap(96, 96, Bitmap.Config.ARGB_8888)
        val graphics = Graphics2D(instrumentation.targetContext, Canvas(bitmap))
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        assertEquals(AndroidRetainedGlyphCanvasBackend.DRAWN, graphics.drawRetainedGlyphs(intArrayOf(glyphId), floatArrayOf(16f, 64f), stableId!!, generation, 32f))
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
        var painted = false
        for (y in 0 until bitmap.height) for (x in 0 until bitmap.width) {
            if (bitmap.getPixel(x, y) ushr 24 != 0) painted = true
        }
        assertTrue(painted)
    }

    @Test
    fun writesDeterministicSharedScriptPngAndMetadata() {
        assumeTrue(Build.VERSION.SDK_INT >= 31)
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        val rows = listOf(
            ScriptRow("emoji", "👨‍👩‍👧‍👦"),
            ScriptRow("thai", "สวัสดีชาวโลก"),
            ScriptRow("devanagari", "नमस्ते दुनिया"),
            ScriptRow("hebrew", "שלום עולם", rtl = true),
            ScriptRow("arabic", "مرحبا بالعالم", rtl = true),
            ScriptRow("cjk", "中文换行"),
            ScriptRow("latin", "office affinity")
        )
        val first = renderSharedScriptBitmap(rows)
        val second = renderSharedScriptBitmap(rows)
        assertTrue("shared-script bitmap must be deterministic", first.bitmap.sameAs(second.bitmap))
        assertEquals(rows.map { it.name }, first.scriptsWithGlyphs)
        assertEquals(first.glyphCount, second.glyphCount)
        assertEquals(first.batchCount, second.batchCount)
        assertEquals(first.fontCount, second.fontCount)
        assertTrue("fallback fonts must be retained and reused across glyphs", first.fontCount < first.glyphCount)

        val pixels = IntArray(first.bitmap.width * first.bitmap.height)
        first.bitmap.getPixels(pixels, 0, first.bitmap.width, 0, 0, first.bitmap.width, first.bitmap.height)
        val nonWhitePixels = pixels.count { it != Color.WHITE }
        assertTrue("shared-script bitmap must contain visible ink", nonWhitePixels > 1_000)
        assertTrue("shared-script bitmap must keep an opaque background",
            pixels.all { Color.alpha(it) == 255 })

        val outputDirectory = File(context.getExternalFilesDir(null), "markline-loop659")
        assertTrue(outputDirectory.exists() || outputDirectory.mkdirs())
        val png = File(outputDirectory, "android-system-script-matrix.png")
        FileOutputStream(png).use { stream ->
            assertTrue(first.bitmap.compress(Bitmap.CompressFormat.PNG, 100, stream))
        }
        val rgbaSha256 = sha256(ByteBuffer.allocate(pixels.size * 4).apply {
            pixels.forEach(::putInt)
        }.array())
        val metadata = JSONObject().apply {
            put("schema", "markline-native-golden-v1")
            put("platform", "android")
            put("renderer", "TextRunShaper+AndroidRetainedGlyphCanvasBackend")
            put("paragraphDirection", "per-run")
            put("apiLevel", Build.VERSION.SDK_INT)
            put("model", Build.MODEL)
            put("buildFingerprintSha256", sha256(Build.FINGERPRINT.toByteArray(Charsets.UTF_8)))
            put("width", first.bitmap.width)
            put("height", first.bitmap.height)
            put("background", "#FFFFFFFF")
            put("rgbaSha256", rgbaSha256)
            put("nonWhitePixels", nonWhitePixels)
            put("retainedGlyphCount", first.glyphCount)
            put("retainedBatchCount", first.batchCount)
            put("resolvedFontCount", first.fontCount)
            put("scripts", JSONArray(first.scriptsWithGlyphs))
        }
        File(outputDirectory, "android-system-script-matrix.json").writeText(metadata.toString(2))
        Log.i("MarklineLoop659", "artifact=${png.absolutePath} rgbaSha256=$rgbaSha256 " +
            "nonWhite=$nonWhitePixels glyphs=${first.glyphCount} batches=${first.batchCount} " +
            "fonts=${first.fontCount}")
    }

    private data class ScriptRow(val name: String, val text: String, val rtl: Boolean = false)

    private data class RetainedGlyphBatch(val script: String, val glyphIds: IntArray, val positions: FloatArray, val stableFontId: String)

    private data class RetainedScriptRender(
        val bitmap: Bitmap,
        val glyphCount: Int,
        val batchCount: Int,
        val fontCount: Int,
        val scriptsWithGlyphs: List<String>
    )

    private fun renderSharedScriptBitmap(rows: List<ScriptRow>): RetainedScriptRender {
        val bitmap = Bitmap.createBitmap(400, 448, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        canvas.drawColor(Color.WHITE)
        val paint = TextPaint().apply {
            isAntiAlias = true
            color = Color.BLACK
            textSize = 46f
        }

        val fontIds = linkedMapOf<Any, String>()
        val retainedFonts = linkedMapOf<String, Any>()
        val batches = mutableListOf<RetainedGlyphBatch>()
        val scriptsWithGlyphs = mutableListOf<String>()
        rows.forEachIndexed { index, row ->
            val positioned = shapeTextRun(row, index * 64f + 48f, paint)
            val glyphCount = invokeInt(positioned, "glyphCount")
            assertTrue("${row.name} must shape at least one glyph", glyphCount > 0)
            scriptsWithGlyphs += row.name
            var batchStart = 0
            while (batchStart < glyphCount) {
                val font = invoke(positioned, "getFont", batchStart)
                var batchEnd = batchStart + 1
                while (batchEnd < glyphCount && invoke(positioned, "getFont", batchEnd) == font) {
                    batchEnd++
                }
                val stableId = fontIds[font] ?: "android-system-font:${fontIds.size}".also {
                    fontIds[font] = it
                    retainedFonts[it] = font
                }
                val glyphIds = IntArray(batchEnd - batchStart) { offset ->
                    invokeInt(positioned, "getGlyphId", batchStart + offset)
                }
                val positions = FloatArray(glyphIds.size * 2)
                glyphIds.indices.forEach { offset ->
                    val glyphIndex = batchStart + offset
                    positions[offset * 2] = invokeFloat(positioned, "getGlyphX", glyphIndex)
                    positions[offset * 2 + 1] = invokeFloat(positioned, "getGlyphY", glyphIndex)
                }
                batches += RetainedGlyphBatch(row.name, glyphIds, positions, stableId)
                batchStart = batchEnd
            }
        }

        val generation = 659L
        val registry = AndroidRetainedGlyphFontRegistry()
        assertTrue(registry.publish(generation, retainedFonts))
        val graphics = Graphics2D(InstrumentationRegistry.getInstrumentation().targetContext, canvas)
        graphics.setRetainedGlyphFontResolver(registry)
        graphics.setColor(Color.BLACK)
        assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
        batches.forEach { batch ->
            assertEquals("${batch.script} retained glyph batch must draw",
                AndroidRetainedGlyphCanvasBackend.DRAWN,
                graphics.drawRetainedGlyphs(batch.glyphIds, batch.positions, batch.stableFontId, generation, 46f))
        }
        assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
        return RetainedScriptRender(
            bitmap,
            batches.sumOf { it.glyphIds.size },
            batches.size,
            retainedFonts.size,
            scriptsWithGlyphs
        )
    }

    private fun shapeTextRun(row: ScriptRow, baseline: Float, paint: TextPaint): Any {
        val shaper = Class.forName("android.graphics.text.TextRunShaper")
        val method = shaper.getMethod(
            "shapeTextRun",
            CharSequence::class.java,
            Integer.TYPE, Integer.TYPE, Integer.TYPE, Integer.TYPE,
            java.lang.Float.TYPE, java.lang.Float.TYPE, java.lang.Boolean.TYPE,
            android.graphics.Paint::class.java
        )
        val originX = if (row.rtl) 388f else 12f
        return requireNotNull(method.invoke(null, row.text, 0, row.text.length, 0, row.text.length, originX, baseline, row.rtl, paint))
    }

    private fun invoke(target: Any, method: String, index: Int): Any = requireNotNull(target.javaClass.getMethod(method, Integer.TYPE).invoke(target, index))

    private fun invokeInt(target: Any, method: String, index: Int? = null): Int {
        val value = if (index == null) target.javaClass.getMethod(method).invoke(target)
        else target.javaClass.getMethod(method, Integer.TYPE).invoke(target, index)
        return (value as Number).toInt()
    }

    private fun invokeFloat(target: Any, method: String, index: Int): Float =
        (target.javaClass.getMethod(method, Integer.TYPE).invoke(target, index) as Number).toFloat()

    private fun sha256(bytes: ByteArray): String = MessageDigest.getInstance("SHA-256")
        .digest(bytes)
        .joinToString("") { byte -> "%02x".format(byte) }
}
