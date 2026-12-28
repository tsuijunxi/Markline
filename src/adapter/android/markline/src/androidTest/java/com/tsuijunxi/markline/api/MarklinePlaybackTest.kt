//
//  MarklinePlaybackTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.runtime.DocumentBuildSession

import android.app.Application
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.SystemClock
import android.util.TypedValue
import android.view.View
import android.widget.FrameLayout
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklinePlaybackTest {
    @Test fun buildDemandTracksPauseVisibilityAndDetachment() {
        val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        lateinit var view: MarklinePlaybackView
        lateinit var host: FrameLayout
        val demands = mutableListOf<Boolean>()
        try {
            main {
                host = FrameLayout(activity)
                view = MarklinePlaybackView(activity)
                view.playbackEnabled = true
                view.buildDemandHandler = { demands.add(it) }
                assertEquals(false, demands.last())
                host.addView(view, FrameLayout.LayoutParams(320, 300))
                activity.setContentView(host)
            }
            instrumentation.waitForIdleSync()
            main {
                assertEquals(true, demands.last())
                view.playbackPaused = true; assertEquals(false, demands.last())
                view.playbackPaused = false; assertEquals(true, demands.last())
                view.visibility = View.GONE; assertEquals(false, demands.last())
                view.visibility = View.VISIBLE; assertEquals(true, demands.last())
                host.removeView(view); assertEquals(false, demands.last())
                view.playbackEnabled = false; assertEquals(true, demands.last())
            }
        } finally { main { view.release(); activity.finish() } }
    }

    @Test fun hardwareWindowRevealsCharactersWithinOneRow() =
        assertHardwareCharacters("ABCDEFGHIJKLMNO\n\nHidden tail")
    @Test fun hardwareWindowRevealsCodeCharactersWithinOneRow() =
        assertHardwareCharacters("```text\nABCDEFGHIJKLMNO\nsecond line\n```")
    @Test fun hardwareWindowRevealsTableCharactersWithinOneCell() =
        assertHardwareCharacters("| ABCDEFGHIJKLMNO | other |\n|---|---|\n| next | row |\n")

    private fun captureHardware(view: View, activity: android.app.Activity): IntArray {
        SystemClock.sleep(200)
        val rect = android.graphics.Rect()
        main {
            assertTrue(view.isHardwareAccelerated)
            val position = IntArray(2)
            view.getLocationInWindow(position)
            rect.set(position[0], position[1], position[0] + view.width, position[1] + view.height)
        }
        val bitmap = Bitmap.createBitmap(rect.width(), rect.height(), Bitmap.Config.ARGB_8888)
        val done = java.util.concurrent.CountDownLatch(1)
        var status = -1
        android.view.PixelCopy.request(activity.window, rect, bitmap, { status = it; done.countDown() }, android.os.Handler(android.os.Looper.getMainLooper()))
        assertTrue(done.await(5, java.util.concurrent.TimeUnit.SECONDS))
        assertEquals(android.view.PixelCopy.SUCCESS, status)
        val pixels = IntArray(bitmap.width * bitmap.height)
        bitmap.getPixels(pixels, 0, bitmap.width, 0, 0, bitmap.width, bitmap.height)
        bitmap.recycle()
        return pixels
    }
    @Test fun reboundTableSurvivesNaturalHardwarePlaybackCompletion() =
        assertReboundBlockCompletion("| First | Second |\n|---|---|\n| alpha | beta |\n", "| gamma continues | delta continues |\n")

    @Test fun reboundCodeSurvivesNaturalHardwarePlaybackCompletion() =
        assertReboundBlockCompletion("```text\nalpha\n", "beta continues for another line\n```\n")

    private fun assertReboundBlockCompletion(prefix: String, suffix: String) {
        val first = build(prefix)
        val latest = build(prefix + suffix)
        val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        lateinit var view: MarklinePlaybackView
        var reference: MarklinePlaybackView? = null
        try {
            main {
                activity.window.setBackgroundDrawable(android.graphics.drawable.ColorDrawable(android.graphics.Color.WHITE))
                view = MarklinePlaybackView(activity)
                view.playbackEnabled = true; view.playbackPaused = true; view.playbackRate = 10.0
                view.applyStreamUpdate(update(first.retain(), 1))
                view.showAll()
                // Scrollbar fade timing is independent of the retained content.
                (view.contentView.getChildAt(0) as com.tsuijunxi.markline.native_.view.BlockContainerView).scrollView.isHorizontalScrollBarEnabled = false
                activity.setContentView(view, FrameLayout.LayoutParams((200 * screenDensity).toInt(), FrameLayout.LayoutParams.WRAP_CONTENT))
            }
            captureHardware(view, activity)
            main {
                val host = view.contentView.getChildAt(0)
                view.applyStreamUpdate(update(latest.retain(), 2, true))
                assertSame("Regression must exercise a reused native block", host, view.contentView.getChildAt(0))
                (host as com.tsuijunxi.markline.native_.view.BlockContainerView).scrollView.isHorizontalScrollBarEnabled = false
                assertTrue(view.isPlaying)
                view.playbackPaused = false; view.advancePlayback(0.1); view.playbackPaused = true
            }
            // Commit the background-only display list before removing its foreground.
            captureHardware(view, activity)
            main {
                view.playbackPaused = false
                var ticks = 0
                while (view.isPlaying && ticks++ < 1000) view.advancePlayback(0.1)
                view.playbackPaused = true
                assertTrue(view.isPlaybackComplete)
            }
            val completed = captureHardware(view, activity)
            // A second hardware frame also verifies that this was not a one-frame glitch.
            assertArrayEquals(completed, captureHardware(view, activity))
            main {
                view.playbackEnabled = false
                view.playbackEnabled = true
                view.playbackPaused = false; view.advancePlayback(0.1); view.playbackPaused = true
            }
            val restarted = captureHardware(view, activity)
            assertTrue(restarted.size <= completed.size)
            assertFalse("Restart must not reuse complete text behind the foreground mask",
                restarted.contentEquals(completed.copyOf(restarted.size)))
            main { view.showAll() }
            assertArrayEquals(completed, captureHardware(view, activity))
            main {
                reference = MarklinePlaybackView(activity).also {
                    it.adoptDocument(latest.retain())
                    (it.contentView.getChildAt(0) as com.tsuijunxi.markline.native_.view.BlockContainerView).scrollView.isHorizontalScrollBarEnabled = false
                    activity.setContentView(it, FrameLayout.LayoutParams((200 * screenDensity).toInt(), FrameLayout.LayoutParams.WRAP_CONTENT))
                }
            }
            val expected = captureHardware(requireNotNull(reference), activity)
            assertArrayEquals("Natural playback completion must retain all table/code pixels", expected, completed)
        } finally {
            main { view.release(); reference?.release(); activity.finish() }
            first.close(); latest.close()
        }
    }

    private fun assertHardwareCharacters(source: String) {
        val document = build(source)
        val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        lateinit var view: MarklinePlaybackView
        try {
            main {
                view = MarklinePlaybackView(activity)
                activity.window.setBackgroundDrawable(android.graphics.drawable.ColorDrawable(android.graphics.Color.WHITE))
                view.playbackEnabled = true
                view.adoptDocument(document.retain())
                view.playbackRate = 10.0
                view.advancePlayback(0.1)
                view.playbackPaused = true
                activity.setContentView(view, FrameLayout.LayoutParams((200 * screenDensity).toInt(), FrameLayout.LayoutParams.WRAP_CONTENT))
            }
            val first = captureHardware(view, activity)
            main {
                view.playbackPaused = false
                view.advancePlayback(0.1)
                view.playbackPaused = true
            }
            val second = captureHardware(view, activity)
            assertEquals(first.size, second.size)
            assertFalse("Hardware window must reveal another character without waiting for a new row", first.contentEquals(second))
        } finally {
            main { view.release(); activity.finish() }
            document.close()
        }
    }
    @Test fun fractionalWidthViewPaintsInsideAWiderCanvas() {
        MarklineEngine.init(context.applicationContext as Application)
        val param = MarklineParam("Viewport text", MLSize(200.75f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
        requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
            main {
                val view = MarklineView(context)
                view.mountDocument(document)
                val width = kotlin.math.round(200.75f * screenDensity).toInt()
                val height = kotlin.math.ceil(document.getHeight() * screenDensity).toInt().coerceAtLeast(1)
                view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
                view.layout(0, 0, width, height)
                val bitmap = Bitmap.createBitmap(width + 100, height, Bitmap.Config.ARGB_8888)
                try {
                    view.draw(Canvas(bitmap))
                    val pixels = IntArray(bitmap.width * bitmap.height)
                    bitmap.getPixels(pixels, 0, bitmap.width, 0, 0, bitmap.width, bitmap.height)
                    assertTrue("Fractional layout width must paint using the view width, not the wider canvas", pixels.any { android.graphics.Color.alpha(it) > 0 })
                } finally {
                    bitmap.recycle()
                    view.release()
                }
            }
        }
    }
    @Test fun independentRelayoutPreservesProgressAndPendingRevision() {
        val first = build("First")
        val latest = build("First latest content repeated long enough to occupy several lines before the end.")
        lateinit var view: MarklinePlaybackView
        val done = java.util.concurrent.CountDownLatch(1)
        var adopted = false
        main {
            view = MarklinePlaybackView(context); view.playbackEnabled = true
            view.applyStreamUpdate(update(first, 1)); paint(view)
            view.advancePlayback(0.02)
            view.applyStreamUpdate(update(latest, 2, true))
            val param = MarklineParam("ignored", MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(30f, TypedValue.COMPLEX_UNIT_DIP))
            view.contentView.updateAppearance(param) { adopted = it; done.countDown() }
        }
        assertTrue(done.await(10, java.util.concurrent.TimeUnit.SECONDS)); assertTrue(adopted)
        main {
            assertTrue(view.isPlaying); assertFalse(view.isPlaybackComplete)
            assertEquals(0L, first.getDocumentGeneration())
            assertTrue(latest.getDocumentGeneration() != 0L)
            val field = MarklineView::class.java.getDeclaredField("document").apply { isAccessible = true }
            val rebuilt = field.get(view.contentView) as MarklineDocument
            assertEquals("First", rebuilt.sourceContent())
            assertEquals("Fi", view.contentDescription.toString())
            repeat(200) { view.advancePlayback(0.15) }
            assertTrue(view.isPlaybackComplete)
            assertEquals(latest.getHeight().toFloat(), view.displayHeight, 0.01f)
            view.release()
            assertEquals(0L, rebuilt.getDocumentGeneration()); assertEquals(0L, latest.getDocumentGeneration())
        }
    }
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    @Test fun fadingSettlesAfterRevealAndShowAllCancelsIt() {
        build("AB").use { document -> main {
            val view = MarklinePlaybackView(context)
            view.playbackEnabled = true; view.textFadeEnabled = true; view.playbackRate = 100.0
            var completed = 0
            view.listener = object : MarklinePlaybackView.Listener {
                override fun onPlaybackComplete(view: MarklinePlaybackView) { ++completed }
            }
            view.adoptDocument(document.retain())
            view.advancePlayback(0.1)
            assertFalse(view.isPlaying); assertTrue(view.isFading)
            assertFalse(view.isPlaybackComplete); assertEquals(0, completed)
            val first = paint(view)
            view.advancePlayback(0.1); val middle = paint(view)
            assertFalse(first.contentEquals(middle))
            view.advancePlayback(0.21)
            assertFalse(view.isFading); assertTrue(view.isPlaybackComplete); assertEquals(1, completed)
            view.advancePlayback(0.1); assertEquals(1, completed)
            view.adoptDocument(document.retain()); view.advancePlayback(0.1)
            assertTrue(view.isFading); view.showAll()
            assertFalse(view.isFading); assertTrue(view.isPlaybackComplete)
            view.release()
        } }
    }

    @Test fun loadingAndNativeBlockFadePreserveFinalPixels() {
        for (source in listOf("AB😀", "```cpp\nint value = 1;\n```", "| A | B |\n|---|---|\n| x | y |")) {
            build(source).use { document -> main {
                val view = MarklinePlaybackView(context)
                view.playbackEnabled = true; view.textFadeEnabled = true; view.playbackRate = 10000.0
                view.applyStreamUpdate(update(document.retain(), 1), false)
                assertFalse(view.loadingIndicatorVisible)
                view.loadingIndicatorEnabled = true
                assertFalse(view.loadingIndicatorVisible)
                assertNull(view.loadingIndicatorRect)
                view.advancePlayback(0.15)
                assertTrue(view.loadingIndicatorVisible) // No buffered content, though text is fading.
                // Native blocks may clip their trailing caret; only prose guarantees a dot rect here.
                if (source == "AB😀") assertNotNull(view.loadingIndicatorRect)
                view.loadingIndicatorEnabled = false
                val first = paint(view)
                view.advancePlayback(0.15); val middle = paint(view)
                assertFalse(source, first.contentEquals(middle))
                view.advancePlayback(0.16); val settled = paint(view)
                view.showAll(); assertArrayEquals(source, settled, paint(view))
                view.loadingIndicatorEnabled = true
                assertTrue(view.loadingIndicatorVisible) // Still waiting for final input.
                view.applyStreamUpdate(update(document.retain(), 2, true), false)
                view.showAll(); assertFalse(view.loadingIndicatorVisible)
                view.release()
            } }
        }
    }

    @Test fun loadingOnlyAppearsWhenRevealBufferIsEmpty() {
        build("A").use { first -> build("AB").use { second -> build("ABC").use { third -> main {
            val view = MarklinePlaybackView(context)
            view.playbackEnabled = true; view.playbackRate = 10000.0
            view.loadingIndicatorEnabled = true; view.textFadeEnabled = true
            assertFalse(view.loadingIndicatorVisible)
            view.applyStreamUpdate(update(first.retain(), 1), false)
            assertFalse(view.isPlaying); assertFalse(view.isFading); assertTrue(view.loadingIndicatorVisible)
            view.advancePlayback(0.15)
            assertFalse(view.isPlaying); assertFalse(view.isFading); assertTrue(view.loadingIndicatorVisible)
            view.playbackPaused = true
            assertFalse(view.loadingIndicatorVisible); assertNull(view.loadingIndicatorRect)
            view.playbackPaused = false
            assertTrue(view.loadingIndicatorVisible)
            view.applyStreamUpdate(update(second.retain(), 2), false)
            assertTrue(view.isPlaying); assertFalse(view.loadingIndicatorVisible)
            view.applyStreamUpdate(update(third.retain(), 3), false)
            assertFalse(view.loadingIndicatorVisible)
            view.advancePlayback(0.15); view.advancePlayback(0.15)
            assertFalse(view.isPlaying); assertTrue(view.loadingIndicatorVisible)
            view.applyStreamUpdate(update(third.retain(), 4, true), false)
            assertTrue(view.isFading); assertFalse(view.loadingIndicatorVisible)
            view.release(); assertFalse(view.loadingIndicatorVisible)
        } } } }
    }

    private val context get() = instrumentation.targetContext
    private fun main(block: () -> Unit) {
        var failure: Throwable? = null
        instrumentation.runOnMainSync { try { block() } catch (error: Throwable) { failure = error } }
        failure?.let { throw it }
    }
    private fun build(text: String): MarklineDocument {
        MarklineEngine.init(context.applicationContext as Application)
        return requireNotNull(MarklineEngine.buildDocument(MarklineParam(text, MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))))
    }
    private fun update(document: MarklineDocument, revision: Long, final: Boolean = false) = MarklineStreamUpdate(revision, MarklineStreamRenderStatus.PUBLISHED, final, document)
    private fun paint(view: MarklinePlaybackView): IntArray {
        val width = (200 * screenDensity).toInt()
        val height = kotlin.math.ceil(view.displayHeight * screenDensity).toInt().coerceAtLeast(1)
        view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
        view.layout(0, 0, width, height)
        val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        view.draw(canvas)
        val pixels = IntArray(width * height)
        bitmap.getPixels(pixels, 0, width, 0, 0, width, height)
        assertEquals(width, canvas.width)
        bitmap.recycle()
        return pixels
    }
    @Test fun unicodeProgressUsesExistingClustersWithoutRebuilding() {
        build("A é 👨‍👩‍👧‍👦 שלום").use { document ->
            val generation = document.getDocumentGeneration()
            val first = document.playbackFrame(1.0)
            assertEquals("A", first.text); assertFalse(first.complete)
            val full = document.playbackFrame(Double.POSITIVE_INFINITY)
            assertTrue(full.text.contains("👨‍👩‍👧‍👦"))
            for (i in 0 until full.total.toInt()) {
                val text = document.playbackFrame(i.toDouble()).text
                assertFalse(text.contains("�"))
                assertFalse(text.endsWith("\u200d"))
                if (text.contains("👨")) assertTrue(text.contains("👨‍👩‍👧‍👦"))
                assertFalse(text.endsWith("e"))
            }
            assertEquals(generation, document.getDocumentGeneration())
        }
    }
    @Test fun finalCompletionIsIndependentOfNetworkAndFiresOnce() {
        val document = build("Still revealing")
        main {
            val view = MarklinePlaybackView(context); view.playbackEnabled = true
            var completed = 0; view.playbackCompletionHandler = { completed++ }
            view.applyStreamUpdate(update(document, 1)); view.showAll()
            assertFalse(view.isPlaybackComplete); assertEquals(0, completed)
            view.applyStreamUpdate(update(document, 2, true))
            assertTrue(view.isPlaybackComplete); assertEquals(1, completed)
            view.showAll(); view.advancePlayback(1.0); assertEquals(1, completed)
            view.release()
        }
    }
    @Test fun mixedMetricsAndAttachmentsDoNotShrinkTheVisibleHeight() {
        for (text in listOf("Hello <sup>2</sup> and <sub>3</sub> text\n\nNext", "![Diagram](https://example.com/image.png)\n\nTail", "**Bold** [link](https://example.com) &amp; é 👨‍👩‍👧‍👦\n\nNext")) {
            build(text).use { document ->
                val total = document.playbackFrame(Double.POSITIVE_INFINITY).total.toInt()
                var previous = 0f
                for (i in 0..total) {
                    val frame = document.playbackFrame(i.toDouble())
                    assertTrue(frame.height + 0.01f >= previous); previous = frame.height
                }
            }
        }
    }
    @Test fun adoptionReleasesReplacedDocumentsAndRejectsClosedOrWorkerInput() {
        MarklineEngine.init(context.applicationContext as Application)
        val initial = DocumentBuildSession.activeNativeDocumentHandlesForTesting()
        val first = build("first playback")
        val second = build("second playback")
        val closed = build("closed playback")
        closed.close()
        lateinit var view: MarklinePlaybackView
        main { view = MarklinePlaybackView(context) }
        try {
            assertFalse(view.adoptDocument(first))
            assertTrue(first.getWidth() > 0)
            main {
                assertTrue(view.adoptDocument(first))
                assertFalse(view.adoptDocument(closed))
                assertTrue(first.getWidth() > 0)
                assertTrue(view.adoptDocument(second))
                assertEquals(0, first.getWidth())
                view.release()
                assertEquals(0, second.getWidth())
            }
        } finally { main { view.release() }; first.close(); second.close(); closed.close() }
        assertEquals(initial, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
    }

    @Test fun preparedDocumentSupportsIndependentViewsAndClosedHandlesFailSafely() {
        val document = build("ABCDEFG\n\nSecond")
        assertTrue(document.preparePlayback())
        main {
            val a = MarklinePlaybackView(context); val b = MarklinePlaybackView(context)
            a.playbackEnabled = true; b.playbackEnabled = true; a.adoptDocument(document.retain()); b.adoptDocument(document.retain())
            a.playbackRate = 10.0; b.playbackRate = 10.0
            a.advancePlayback(0.1); b.advancePlayback(0.15); b.advancePlayback(0.1)
            assertEquals("AB", a.contentDescription); assertEquals("ABC", b.contentDescription)
            a.release(); b.release()
        }
        document.close(); assertFalse(document.preparePlayback()); assertTrue(document.playbackFrame(10.0).complete)
    }
    @Test fun codeTableAndQuotePixelsMatchImmediateAtCompletion() {
        for (source in listOf("```text\nalpha\n\nomega\n```", "| A | B |\n|---|---|\n| C | D |\n| E | F |", "> quoted **words** and a link\n\nNext paragraph")) {
            build(source).use { document -> main {
                val view = MarklinePlaybackView(context); view.playbackEnabled = true; view.adoptDocument(document.retain()); view.playbackRate = 40.0
                view.advancePlayback(0.1); assertTrue(paint(view).isNotEmpty())
                view.showAll()
                val immediate = MarklinePlaybackView(context); immediate.adoptDocument(document.retain())
                assertArrayEquals(paint(immediate), paint(view))
                view.release(); immediate.release()
            } }
        }
    }
    @Test fun codeAndTableRevealClustersWithIndependentRowChrome() {
        for (source in listOf("```text\nalpha\n\nomega\n```", "| alpha | beta |\n|---|---|\n| gamma | delta |\n")) {
            build(source).use { document ->
                val first = document.playbackFrame(1.0)
                val second = document.playbackFrame(2.0)
                assertEquals("a", first.text); assertEquals("al", second.text)
                assertFalse(first.complete)
                assertTrue(first.activeBlockContainerId.isNotEmpty())
                assertTrue(first.chromeClips.isNotEmpty())
                assertTrue(first.chromeClips[2] > first.clips[first.clips.size - 2])
                assertEquals(first.height, second.height, 0.01f)
            }
        }
    }
    @Test fun codeAndTableKeepGraphemesIntactAcrossFallbackRuns() {
        for (source in listOf("```text\né👨‍👩‍👧‍👦X\n```", "| é👨‍👩‍👧‍👦X | other |\n|---|---|\n| next | row |\n")) {
            build(source).use { document ->
                val total = document.playbackFrame(Double.POSITIVE_INFINITY).total
                for (progress in 1 until total.toInt()) {
                    val text = document.playbackFrame(progress.toDouble()).text
                    assertTrue(text.startsWith("é"))
                    if (text.contains("👨")) assertTrue(text.contains("👨‍👩‍👧‍👦"))
                }
            }
        }
        build("```text\ne").use { first -> build("```text\néX\n```").use { next ->
            assertEquals("é", next.playbackFrame(0.0, first.playbackFrame(Double.POSITIVE_INFINITY).sourceEnd).text)
        } }
    }

    @Test fun nativeScrollPositionControlsPlaybackWithoutRewindingOnScrollBack() {
        build("```text\n${"W".repeat(240)}\nNEXT\n```").use { document -> main {
            val view = MarklinePlaybackView(context)
            view.playbackEnabled = true; view.playbackRate = 10.0; view.adoptDocument(document.retain())
            view.advancePlayback(0.1); paint(view)
            val host = view.contentView.getChildAt(0) as com.tsuijunxi.markline.native_.view.BlockContainerView
            host.scrollView.scrollTo((400 * screenDensity).toInt(), 0)
            view.advancePlayback(0.1)
            val shown = view.contentDescription.toString()
            assertTrue(shown.length > 20)
            view.playbackPaused = true; host.scrollView.scrollTo(0, 0)
            view.advancePlayback(0.1); assertEquals(shown, view.contentDescription)
            view.playbackPaused = false; view.advancePlayback(0.1)
            assertTrue(view.contentDescription.toString().startsWith(shown))
            view.release()
        } }
    }

    @Test fun buildDemandLeadTimeIgnoresHiddenCodeTail() {
        build("```text\n${"W".repeat(240)}\n```").use { document ->
            val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            val activity = instrumentation.startActivitySync(intent)
            lateinit var view: MarklinePlaybackView
            try { main {
                view = MarklinePlaybackView(activity)
                view.playbackEnabled = true; view.playbackRate = 10.0
                var needed = true
                view.buildDemandHandler = { needed = it }
                activity.setContentView(view, FrameLayout.LayoutParams((200 * screenDensity).toInt(), 300))
                view.adoptDocument(document.retain())
                assertFalse(needed)
                assertTrue(document.playbackFrame(0.0).total > 200)
                view.playbackRate = 60.0
                assertTrue("Hidden columns postponed prefetch", needed)
            } } finally { main { view.release(); activity.finish() } }
        }
    }

    @Test fun hiddenCodeAndTableTailsDoNotConsumeVisiblePlaybackTime() {
        for (source in listOf("```text\n${"W".repeat(240)}\nNEXT\n```", "| ABCDEFGHIJKLMNOPQRSTUVWX | ${"W".repeat(240)} |\n|---|---|\n| NEXT | Tail |\n")) {
            build(source).use { document -> main {
                val total = document.playbackFrame(Double.POSITIVE_INFINITY).total
                val view = MarklinePlaybackView(context)
                view.playbackEnabled = true; view.playbackRate = 10.0; view.adoptDocument(document.retain())
                var steps = 0
                while (view.isPlaying && view.contentDescription?.contains("NEXT") != true && steps < 60) {
                    view.advancePlayback(0.1); ++steps
                }
                assertTrue("Hidden suffix still consumed per-character time", steps < 60)
                assertTrue(view.contentDescription?.contains("NEXT") == true || view.isPlaybackComplete)
                assertEquals(total, document.playbackFrame(Double.POSITIVE_INFINITY).total, 0.0)
                view.release()
            } }
        }
    }

    @Test fun horizontalViewportOverridesSkipOnlyHiddenReadyClusters() {
        build("```text\n${"W".repeat(240)}\n```\n\nAfter").use { document ->
            val skipped = document.advancePlaybackProgress(0.0, 0.0, doubleArrayOf(0.0, 400.0))
            assertTrue(skipped > 20 && skipped < 240)
            assertEquals(skipped + 1, document.advancePlaybackProgress(skipped, 1.0, doubleArrayOf(0.0, 400.0)), 0.0001)
            assertTrue(document.advancePlaybackProgress(skipped, 0.0, null) >= skipped)
            val hidden = document.playbackFrame(document.advancePlaybackProgress(0.0, 0.0, doubleArrayOf(0.0, 100000.0)))
            assertTrue(hidden.text.contains("W".repeat(240)))
            assertFalse(hidden.text.contains("After")); assertFalse(hidden.complete)
        }
    }

    @Test fun codeAndTableUseTheProsePlaybackRate() {
        for (source in listOf("```text\nabcdefghijklmnop\n```", "| abcdefghijklmnop | other |\n|---|---|\n| tail | tail |\n")) {
            build(source).use { document -> main {
                val view = MarklinePlaybackView(context)
                view.playbackEnabled = true; view.adoptDocument(document.retain())
                assertEquals(60.0, view.playbackRate, 0.0)
                view.advancePlayback(0.05)
                assertTrue(view.displayHeight > 0f); assertEquals("abcd", view.contentDescription)
                view.advancePlayback(0.05); assertEquals("abcdefg", view.contentDescription)
                view.adoptDocument(document.retain()); view.playbackRate = 120.0
                view.advancePlayback(0.05); assertEquals("abcdefg", view.contentDescription)
                view.release()
            } }
        }
        build("![Image](https://example.com/row-pacing.png)").use { assertEquals(4.0, it.playbackFrame(Double.POSITIVE_INFINITY).total, 0.0) }
    }
    @Test fun streamCatchUpIsOptInBoundedAndDoesNotChangeStaticPlayback() {
        build("a".repeat(120)).use { document -> main {
            val view = MarklinePlaybackView(context)
            view.playbackRate = 10.0
            view.playbackEnabled = true
            assertFalse(view.streamCatchUpEnabled)
            view.applyStreamUpdate(update(document.retain(), 1))
            view.advancePlayback(0.1)
            assertEquals("aa", view.contentDescription)
            view.streamCatchUpEnabled = true
            view.playbackPaused = true
            view.advancePlayback(30.0)
            assertEquals("aa", view.contentDescription)
            view.playbackPaused = false
            view.advancePlayback(30.0)
            assertEquals("a".repeat(8), view.contentDescription)
            view.streamCatchUpEnabled = false
            view.advancePlayback(0.1)
            assertEquals("a".repeat(9), view.contentDescription)
            view.streamCatchUpEnabled = true
            view.adoptDocument(document.retain())
            view.advancePlayback(0.1)
            assertEquals("aa", view.contentDescription)
            view.release()
        } }
    }

    @Test fun catchUpUsesRemainingTimeOnHandoffAndCompletesOnlyOnce() {
        build("AB").use { first -> build("ABCDEFGHIJKLMNOPQRSTUVWXYZ".repeat(4)).use { last -> main {
            val view = MarklinePlaybackView(context)
            view.playbackRate = 10.0
            view.playbackEnabled = true
            view.streamCatchUpEnabled = true
            var completions = 0
            view.playbackCompletionHandler = { ++completions }
            view.applyStreamUpdate(update(first.retain(), 1))
            view.applyStreamUpdate(update(last.retain(), 2, true))
            view.advancePlayback(0.13)
            // 100 ms for B, then 30 ms at 40 units/s for C.
            assertEquals("ABC", view.contentDescription)
            assertFalse(view.isPlaybackComplete)
            repeat(30) { view.advancePlayback(0.1) }
            assertTrue(view.isPlaybackComplete)
            val displayed = paint(view)
            view.showAll()
            assertArrayEquals(displayed, paint(view))
            assertEquals(1, completions)
            view.release()
        } } }
    }

    @Test fun catchUpDoesNotAccelerateShortBurstsAfterReplacement() {
        build("X".repeat(120)).use { old -> build("abcdefg").use { fresh -> main {
            val view = MarklinePlaybackView(context)
            view.playbackEnabled = true
            view.playbackRate = 10.0
            view.streamCatchUpEnabled = true
            view.applyStreamUpdate(update(old.retain(), 1))
            view.applyStreamUpdate(update(fresh.retain(), 2, true), replacingContent = true)
            view.advancePlayback(0.1)
            assertEquals("ab", view.contentDescription)
            view.release()
        } } }
    }

    @Test fun catchUpIgnoresOffscreenCodeColumns() {
        build("```text\n${"W".repeat(240)}\n```").use { document -> main {
            val view = MarklinePlaybackView(context)
            view.playbackEnabled = true
            view.playbackRate = 60.0
            view.streamCatchUpEnabled = true
            view.applyStreamUpdate(update(document.retain(), 1))
            view.advancePlayback(0.05)
            assertEquals("WWWW", view.contentDescription)
            view.release()
        } }
    }

    @Test fun unusedBudgetContinuesIntoPendingPublication() {
        build("AB").use { first -> build("ABCDEFGHIJKLMNOPQRST").use { last -> main {
            val view = MarklinePlaybackView(context); view.playbackEnabled = true; view.playbackRate = 60.0
            view.applyStreamUpdate(update(first.retain(), 1))
            view.applyStreamUpdate(update(last.retain(), 2, true))
            view.advancePlayback(0.1)
            assertEquals("ABCDEFG", view.contentDescription); assertTrue(view.isPlaying)
            view.release()
        } } }
    }
    @Test fun handoffCallbackCanPauseBeforeUnspentBudgetIsApplied() {
        build("AB").use { first -> build("ABCDEFGHIJKLMNOPQRST").use { last -> main {
            val view = MarklinePlaybackView(context); view.playbackEnabled = true; view.textFadeEnabled = true
            view.applyStreamUpdate(update(first.retain(), 1))
            view.applyStreamUpdate(update(last.retain(), 2, true))
            view.playbackChangeHandler = { playing, _ -> if (playing) view.playbackPaused = true }
            view.advancePlayback(0.1)
            assertTrue(view.playbackPaused); assertEquals("AB", view.contentDescription)
            view.playbackChangeHandler = null; view.release()
        } } }
    }
    @Test fun handoffDoesNotAdvanceAReboundIdenticalDocument() {
        build("AB").use { first -> build("ABCDEFGHIJKLMNOPQRST").use { last -> main {
            val view = MarklinePlaybackView(context); view.playbackEnabled = true; view.textFadeEnabled = true
            view.applyStreamUpdate(update(first, 1)); view.applyStreamUpdate(update(last, 2, true))
            var rebound = false
            view.playbackChangeHandler = { playing, _ ->
                if (playing && !rebound) { rebound = true; assertTrue(view.adoptDocument(last)) }
            }
            view.advancePlayback(0.1)
            assertTrue(rebound); assertEquals("A", view.contentDescription)
            view.playbackChangeHandler = null; view.release()
        } } }
    }
    @Test fun firstClusterIsVisibleBeforeAnyClockTickAndPauseStillHolds() {
        for (source in listOf("éxyz", "👨‍👩‍👧‍👦xyz", "```text\nalpha\n```", "| alpha | beta |\n|---|---|\n| x | y |\n")) {
            build(source).use { document -> main {
                val zero = document.playbackFrame(0.0)
                assertEquals("", zero.text)
                val expected = document.playbackFrame(zero.nextProgress).text
                val view = MarklinePlaybackView(context)
                view.playbackEnabled = true; view.textFadeEnabled = true; view.playbackPaused = true
                view.adoptDocument(document.retain())
                assertEquals("", view.contentDescription)
                view.playbackPaused = false
                assertEquals(expected, view.contentDescription)
                assertFalse(view.isFading); assertTrue(view.isPlaying)
                view.playbackPaused = true; view.advancePlayback(1.0)
                assertEquals(expected, view.contentDescription)
                view.release()
            } }
        }
    }
    @Test fun disabledByDefaultAndHostOwnedDocumentsRemainOpen() {
        build("First\n\nSecond").use { document -> main {
            val view = MarklinePlaybackView(context)
            view.adoptDocument(document.retain())
            assertFalse(view.isPlaying); assertEquals(document.getHeight().toFloat(), view.displayHeight, 0.01f)
            view.playbackEnabled = true; assertTrue(view.isPlaying); assertTrue(view.displayHeight > 0f)
            view.release(); assertTrue(document.getDocumentGeneration() != 0L)
        } }
    }
    @Test fun attachmentClockDropsEarlyVsyncWithoutLosingElapsedTime() {
        val document = build("A".repeat(90) + "\n\n![image](https://example.com/pace.png)")
        val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        try {
            main {
                val view = MarklinePlaybackView(activity)
                view.paceStreamAttachments = true
                view.playbackEnabled = true
                view.playbackRate = 120.0
                activity.setContentView(view, FrameLayout.LayoutParams((200 * screenDensity).toInt(), FrameLayout.LayoutParams.WRAP_CONTENT))
                try {
                    assertTrue(view.applyStreamUpdate(update(document.retain(), 1, true)))
                    val callback = view.javaClass.getDeclaredField("tick").apply { isAccessible = true }.get(view) as android.view.Choreographer.FrameCallback
                    val start = System.nanoTime() - 100_000_000L
                    fun tick(offset: Long): Int {
                        android.view.Choreographer.getInstance().removeFrameCallback(callback)
                        callback.doFrame(start + offset)
                        return requireNotNull(view.contentDescription).length
                    }
                    val first = tick(0L)
                    assertEquals(first, tick(8_333_333L))
                    assertEquals(first, tick(16_666_666L))
                    assertEquals(first, tick(25_000_000L))
                    val second = tick(33_333_334L)
                    assertTrue(second - first in 3..5)
                    assertEquals(second, tick(50_000_000L))
                    assertTrue(tick(100_000_000L) - second in 7..9)
                } finally { view.release() }
            }
        } finally {
            main { activity.finish() }
            document.close()
        }
    }

    @Test fun playbackViewportMatchesUncachedPixelsAcrossRowsAndScrolls() {
        MarklineEngine.init(context.applicationContext as Application)
        val source = "![test](https://example.com/test.png)\n\n" +
            (1..60).joinToString("\n\n") { "Line $it of streaming content" }
        val image = CustomElementRegistration(CustomElementKey.Image, CustomElementProvider { _, _ ->
            PreparedCustomElement.hosted(CustomElementSize(120.0, 45.0), accessibilityText = "test") { ctx, _, _ ->
                View(ctx).apply { setBackgroundColor(android.graphics.Color.BLUE) }
            }
        })
        val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        val width = (200 * screenDensity).toInt()
        val height = (148 * screenDensity).toInt()
        fun capture(paced: Boolean): List<IntArray> {
            val document = requireNotNull(MarklineEngine.buildDocument(MarklineParam(source,
                MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP),
                customElements = listOf(image))))
            lateinit var player: MarklinePlaybackView
            lateinit var scroll: android.widget.ScrollView
            try {
                main {
                    player = MarklinePlaybackView(activity)
                    player.playbackEnabled = true
                    player.paceStreamAttachments = paced
                    player.playbackRate = 200.0
                    scroll = android.widget.ScrollView(activity).apply {
                        isVerticalScrollBarEnabled = false
                        addView(player, width, FrameLayout.LayoutParams.WRAP_CONTENT)
                    }
                    activity.setContentView(scroll, FrameLayout.LayoutParams(width, height))
                    assertTrue(player.applyStreamUpdate(update(document.retain(), 1, true)))
                    repeat(3) { player.advancePlayback(0.12) }
                    player.playbackPaused = true
                }
                instrumentation.waitForIdleSync()
                return listOf(0, 12, 32, 72, 132, 20, 0, -1).map { offset ->
                    main {
                        if (offset < 0) player.showAll()
                        else if (offset > 0) {
                            player.playbackPaused = false
                            player.advancePlayback(0.10)
                            player.playbackPaused = true
                        }
                        scroll.scrollTo(0, (maxOf(offset, 0) * screenDensity).toInt())
                    }
                    captureHardware(scroll, activity)
                }
            } finally {
                main { player.release() }
                document.close()
            }
        }
        try {
            val reference = capture(false)
            val optimized = capture(true)
            assertTrue(reference.first().any { it == android.graphics.Color.BLUE })
            assertFalse(reference.first().contentEquals(reference[3]))
            reference.indices.forEach { assertArrayEquals("capture $it", reference[it], optimized[it]) }
        } finally { main { activity.finish() } }
    }

    @Test fun pacedAttachmentAppendUsesOnlyOneElapsedFrameAndRespectsPause() {
        val prefix = "![Image](https://example.com/pace.png)\n\nA"
        val first = build(prefix)
        val short = build(prefix + "B")
        val longer = build(prefix + "BC" + "x".repeat(60))
        val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        lateinit var view: MarklinePlaybackView
        try {
            main {
                view = MarklinePlaybackView(activity)
                assertFalse(view.paceStreamAttachments)
                view.paceStreamAttachments = true
                view.playbackEnabled = true
                view.playbackRate = 420.0
                assertTrue(first.hasCustomViews())
                assertTrue(view.applyStreamUpdate(update(first.retain(), 1)))
                view.advancePlayback(0.15)
                assertFalse(view.isPlaying)
                activity.setContentView(view, FrameLayout.LayoutParams((200 * screenDensity).toInt(), FrameLayout.LayoutParams.WRAP_CONTENT))
            }
            instrumentation.waitForIdleSync()
            SystemClock.sleep(80)
            main {
                assertTrue(view.applyStreamUpdate(update(short.retain(), 2)))
                assertFalse("One elapsed frame covers a one-character append", view.isPlaying)
            }
            SystemClock.sleep(200)
            main {
                assertTrue(view.applyStreamUpdate(update(longer.retain(), 3, true)))
                assertTrue("Idle time must not be banked for a long append", view.isPlaying)
                view.playbackPaused = true
            }
            SystemClock.sleep(200)
            main {
                assertTrue(view.isPlaying)
                view.playbackPaused = false
            }
            val deadline = SystemClock.uptimeMillis() + 3000L
            var done = false
            while (!done && SystemClock.uptimeMillis() < deadline) {
                SystemClock.sleep(30)
                main { done = view.isPlaybackComplete }
            }
            assertTrue(done)
        } finally {
            main { view.release(); activity.finish() }
            first.close(); short.close(); longer.close()
        }
    }

    @Test fun appendKeepsCompletedParagraphSpacingWithoutRevealingTheNextParagraph() {
        val first = build("First paragraph.\n\n")
        val next = build("First paragraph.\n\nSecond paragraph with more words.")
        main {
            val view = MarklinePlaybackView(context)
            view.playbackEnabled = true
            view.playbackRate = 10000.0
            view.applyStreamUpdate(update(first, 1))
            view.advancePlayback(0.15)
            assertFalse(view.isPlaying)
            val completedHeight = view.displayHeight
            assertEquals(first.getHeight().toFloat(), completedHeight, 0.01f)
            var previousHeight = completedHeight
            view.playbackChangeHandler = { _, height ->
                assertTrue(height + 0.01f >= previousHeight)
                previousHeight = height
            }
            view.applyStreamUpdate(update(next, 2))
            assertTrue(view.isPlaying)
            assertTrue(view.displayHeight + 0.01f >= completedHeight)
            assertFalse(view.contentDescription.toString().contains("Second"))
            view.advancePlayback(0.15)
            assertFalse(view.isPlaying)
            assertEquals(next.getHeight().toFloat(), view.displayHeight, 0.01f)
            view.playbackChangeHandler = null
            view.applyStreamUpdate(update(build("Replacement"), 3), replacingContent = true)
            assertTrue(view.displayHeight > 0f)
            view.showAll()
            view.playbackEnabled = false
            view.playbackEnabled = true
            assertTrue(view.displayHeight > 0f)
            view.release()
        }
    }
    @Test fun finishedStreamCanReplayAndRetainedDocumentKeepsItsGeometry() {
        build("hello 👩‍💻 world\n\n~~~cpp\nint value = 42;\n~~~\n\n尾段").use { document ->
            val full = document.playbackFrame(Double.POSITIVE_INFINITY)
            val first = document.playbackFrame(1.0)
            main {
                val view = MarklinePlaybackView(context)
                try {
                    view.playbackEnabled = true
                    view.playbackRate = 10000.0
                    assertTrue(view.applyStreamUpdate(update(document.retain(), 1, true)))
                    view.advancePlayback(0.15)
                    assertTrue(view.isPlaybackComplete)
                    val pixels = paint(view)
                    view.playbackEnabled = false
                    view.playbackEnabled = true
                    assertTrue(view.isPlaying)
                    view.advancePlayback(0.15)
                    assertTrue(view.isPlaybackComplete)
                    assertArrayEquals(pixels, paint(view))
                } finally {
                    view.release()
                }
            }
            assertEquals(first.sourceEnd, document.playbackFrame(1.0).sourceEnd)
            assertEquals(full.text, document.playbackFrame(Double.POSITIVE_INFINITY).text)
            assertEquals(1, document.getCodeBlocks().size)
        }
    }

    @Test fun revisitingHighlightedLanguagePreservesPixelsAfterAnotherGrammar() {
        fun render(text: String): IntArray {
            val document = build(text)
            lateinit var pixels: IntArray
            main {
                val view = MarklinePlaybackView(context)
                try {
                    assertTrue(view.adoptDocument(document))
                    pixels = paint(view)
                } finally {
                    view.release()
                }
            }
            return pixels
        }
        val cpp = "~~~cpp\nint answer = 42;\n~~~"
        val first = render(cpp)
        render("~~~typescript\nconst value: number = 17;\n~~~")
        assertArrayEquals(first, render(cpp))
        assertFalse(first.contentEquals(render(cpp.replace("42", "55"))))
        assertArrayEquals(first, render(cpp))
    }

    @Test fun latestPendingClosesIntermediateAndDrainsIntoCompleteFinal() {
        val a = build("First"); val b = build("First second"); val c = build("First second third")
        main {
            val view = MarklinePlaybackView(context); view.playbackEnabled = true
            assertTrue(view.applyStreamUpdate(update(a, 1)))
            assertTrue(view.applyStreamUpdate(update(b, 2)))
            assertTrue(view.applyStreamUpdate(update(c, 3, true)))
            assertEquals(0L, b.getDocumentGeneration()); assertTrue(a.getDocumentGeneration() != 0L)
            assertFalse(view.isPlaybackComplete)
            view.playbackRate = 10000.0; view.advancePlayback(0.15)
            assertEquals(0L, a.getDocumentGeneration()); assertTrue(c.getDocumentGeneration() != 0L)
            view.showAll(); assertTrue(view.isPlaybackComplete)
            view.release(); assertEquals(0L, c.getDocumentGeneration())
        }
    }
    @Test fun pausedAndDelayedTicksDoNotAdvanceUnboundedText() {
        build("ABCDEFGHIJKLMNO").use { document -> main {
            val view = MarklinePlaybackView(context); view.playbackEnabled = true; view.playbackPaused = true; view.adoptDocument(document.retain())
            view.playbackRate = 10.0; view.playbackPaused = true
            view.advancePlayback(30.0); assertEquals(0f, view.displayHeight, 0.01f)
            view.playbackPaused = false; view.advancePlayback(30.0)
            assertEquals("AB", view.contentDescription); assertTrue(view.isPlaying)
            view.playbackRate = Double.NaN; assertEquals(60.0, view.playbackRate, 0.01)
            view.release()
        } }
    }
    @Test fun sameLineCharactersDoNotNotifyHeightRepeatedly() {
        build("ABCDEFGHIJKLMNO").use { document -> main {
            val view = MarklinePlaybackView(context); view.playbackEnabled = true; view.adoptDocument(document.retain())
            view.playbackRate = 10.0
            var calls = 0; view.playbackChangeHandler = { _, _ -> calls++ }
            view.advancePlayback(0.1); val height = view.displayHeight
            view.advancePlayback(0.1); assertEquals(height, view.displayHeight, 0.01f); assertEquals(0, calls)
            view.release()
        } }
    }
    @Test fun replaceRejectsStaleAndDiscardsOldPendingOwnership() {
        val a = build("Old"); val b = build("Old pending"); val c = build("Replacement")
        main {
            val view = MarklinePlaybackView(context); view.playbackEnabled = true
            view.applyStreamUpdate(update(a, 1)); view.applyStreamUpdate(update(b, 2))
            view.applyStreamUpdate(update(c, 3), replacingContent = true)
            assertEquals(0L, a.getDocumentGeneration()); assertEquals(0L, b.getDocumentGeneration())
            assertFalse(view.applyStreamUpdate(update(c, 2)))
            view.showAll(); view.release(); assertEquals(0L, c.getDocumentGeneration())
        }
    }
    @Test fun revealingBlocksTouchAndExposesOnlyVisibleAccessibilityText() {
        build("[Visible link](https://example.com)\n\nHidden tail").use { document -> main {
            val view = MarklinePlaybackView(context); view.playbackEnabled = true; view.adoptDocument(document.retain())
            view.advancePlayback(0.05)
            assertFalse(view.contentDescription.toString().contains("Hidden"))
            assertEquals(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS, view.contentView.importantForAccessibility)
            val event = android.view.MotionEvent.obtain(0, 0, android.view.MotionEvent.ACTION_DOWN, 1f, 1f, 0)
            assertTrue(view.onInterceptTouchEvent(event)); event.recycle()
            view.showAll(); assertEquals(View.IMPORTANT_FOR_ACCESSIBILITY_AUTO, view.contentView.importantForAccessibility)
            view.release()
        } }
    }
    @Test fun pixelsAdvanceWithinTheSameRowAndFinallyMatchImmediateRendering() {
        build("ABCDEFGHIJKLMNO\n\nHidden tail").use { document -> main {
            val view = MarklinePlaybackView(context); view.playbackEnabled = true; view.adoptDocument(document.retain()); view.playbackRate = 10.0
            view.advancePlayback(0.1); val first = paint(view)
            view.advancePlayback(0.1); val second = paint(view)
            assertEquals(first.size, second.size); assertFalse(first.contentEquals(second))
            view.showAll(); val final = paint(view)
            val immediate = MarklinePlaybackView(context); immediate.adoptDocument(document.retain())
            assertArrayEquals(paint(immediate), final)
            view.release(); immediate.release()
        } }
    }
    @Test fun detachStopsScheduledTicksAndReleaseDrainsOwnedResults() {
        val document = build("Long content keeps the playback running for many timer ticks.")
        val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        lateinit var view: MarklinePlaybackView
        var created = false
        try {
            main {
                view = MarklinePlaybackView(activity); created = true; view.playbackEnabled = true; view.playbackRate = 10.0
                view.applyStreamUpdate(update(document, 1))
                activity.setContentView(view, FrameLayout.LayoutParams((200 * screenDensity).toInt(), FrameLayout.LayoutParams.WRAP_CONTENT))
            }
            var advanced = false
            val deadline = SystemClock.elapsedRealtime() + 3000
            while (!advanced && SystemClock.elapsedRealtime() < deadline) {
                main { advanced = view.displayHeight > 0 }
                if (!advanced) SystemClock.sleep(16)
            }
            assertTrue("Playback window produced no visible progress", advanced)
            main {
                (view.parent as android.view.ViewGroup).removeView(view)
                val field = view.javaClass.getDeclaredField("scheduled").apply { isAccessible = true }
                assertFalse(field.getBoolean(view))
            }
        } finally {
            main { if (created) view.release(); document.close(); activity.finish() }
        }
        assertEquals(0L, document.getDocumentGeneration())
    }

    @Test fun calibrationSkipsHiddenWorkAndRetainPreservesSchedulingClock() {
        build("```text\n" + "0123456789".repeat(100) + "\n```\n\nEnd").use { document ->
            document.streamBuildStartedAtNanos = System.nanoTime()
            document.retain().use { retained ->
                assertEquals(document.streamBuildStartedAtNanos, retained.streamBuildStartedAtNanos)
                val total = retained.playbackFrame(0.0, includeText = false).total
                val visible = com.tsuijunxi.markline.native_.diagnostics.SamplePaintDiagnostics.visiblePlaybackUnits(retained)
                assertTrue(visible > 0 && visible < total)
                assertTrue(retained.advancePlaybackProgress(0.0, visible + 0.001, null) >= total)
                assertTrue(retained.advancePlaybackProgress(0.0, visible - 0.01, null) < total)
            }
        }
    }
}
