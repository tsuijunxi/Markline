//
//  MarklineLargeMessageProfileTest.kt
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.content.Intent
import android.os.SystemClock
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.*
import org.junit.Assume.assumeTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.Callable
import java.util.concurrent.FutureTask

@RunWith(AndroidJUnit4::class)
class MarklineLargeMessageProfileTest {
    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private fun <T> main(block: () -> T): T {
        val task = FutureTask(Callable { block() }); instrumentation.runOnMainSync(task); return task.get()
    }
    private fun waitFor(message: String, timeout: Long = 15_000, predicate: () -> Boolean) {
        val deadline = SystemClock.elapsedRealtime() + timeout
        while (SystemClock.elapsedRealtime() < deadline) { if (predicate()) return; Thread.sleep(25) }
        fail(message)
    }
    private fun withActivity(seconds: Double, block: (MarklineLargeMessageProfileActivity) -> Unit) {
        val activity = instrumentation.startActivitySync(Intent(instrumentation.targetContext, MarklineLargeMessageProfileActivity::class.java)
            .putExtra("playbackSeconds", seconds).putExtra("inputSeconds", seconds * 0.95)
            .putExtra("fixedLeadSeconds", InstrumentationRegistry.getArguments().getString("fixedLeadSeconds")?.toDouble() ?: -1.0).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MarklineLargeMessageProfileActivity
        try {
            waitFor("Profile window did not attach") { main { activity.window.decorView.hasWindowFocus() && activity.window.decorView.isHardwareAccelerated } }
            block(activity)
        } finally { main { activity.finish() }; instrumentation.waitForIdleSync() }
    }
    private fun validate(activity: MarklineLargeMessageProfileActivity, timeout: Long) {
        try {
            waitFor("Large-message run did not finish", timeout) { main { !activity.isRunning && activity.lastReport != null } }
        } catch (failure: AssertionError) {
            throw AssertionError("Large-message run did not finish: " + main { activity.captureTimedOutRun() }, failure)
        }
        val report = main { activity.lastReport!! }
        assertEquals("complete", report.getString("status"))
        assertFalse(report.getBoolean("interruptedByBackground"))
        assertEquals("PLAYBACK_BUFFERED", report.getString("schedulingPolicy"))
        val counts = report.getJSONObject("totals")
        assertTrue("Playback feedback never reached the stream", counts.getDouble("buildDemandOff") > 0)
        assertEquals(1.0, counts.getDouble("inputMatches"), 0.0)
        assertEquals(report.getInt("inputChunks"), counts.getInt("inputCallbacks"))
        assertEquals(report.getInt("inputChunks") + 1, counts.getInt("updateCallbacks"))
        for (stage in listOf("parse", "layout", "publish", "render", "build")) {
            assertTrue("Missing actual $stage work", counts.getDouble(stage + "Count") > 0)
            assertTrue(counts.getDouble(stage + "Ms") > 0)
        }
        assertTrue(counts.getDouble("layoutCount") <= counts.getDouble("buildCount"))
        assertTrue(counts.getDouble("installedDocuments") <= counts.getDouble("adoptedUpdates"))
        assertTrue(report.getDouble("actualInputSpanMs") >= report.getDouble("plannedInputSpanMs") * 0.9)
        assertTrue(report.getLong("sampledPeakBytes") >= report.getJSONObject("memoryBaseline").getLong("bytes"))
        assertTrue(report.getLong("peakSampleReads") > 0)
        assertEquals(0L, report.getLong("peakSampleFailures"))
        assertTrue(report.isNull("gpuCompletionMs") && report.isNull("actualPresentedMs"))
        val events = report.getJSONArray("events")
        val input = (0 until events.length()).map { events.getJSONObject(it) }.filter { it.getString("kind") == "input" }
        assertEquals(report.getInt("inputChunks"), input.size)
        input.forEachIndexed { index, event ->
            assertEquals(index, event.getInt("index"))
            assertEquals(index * report.getDouble("intervalMs"), event.getDouble("scheduledInputMs"), 0.01)
        }
    }
    private fun release(activity: MarklineLargeMessageProfileActivity) {
        main { activity.releaseRun() }
        waitFor("Release sample was not recorded", 5_000) { main { activity.lastReport?.optString("status") == "released" } }
    }

    @Test fun inputScheduleIsUniformAndPreservesTextClusters() {
        val source = "中文 **bold** 👨‍👩‍👧‍👦 e\u0301 🇨🇳 ".repeat(30)
        val schedule = LargeMessageInputSchedule(source, 36_100.0, 64)
        assertEquals(source, schedule.chunks.joinToString(""))
        assertEquals(0.0, schedule.offsetMillis(0), 0.0)
        assertEquals(36_100.0, schedule.offsetMillis(schedule.chunks.lastIndex), 0.0001)
        val breaks = android.icu.text.BreakIterator.getCharacterInstance(java.util.Locale.ROOT).apply { setText(source) }
        var offset = 0
        for (chunk in schedule.chunks) { offset += chunk.length; assertTrue("Input split a text cluster", breaks.isBoundary(offset)) }
    }

    @Test fun sampleCapturesRealWorkPaintAndMemoryAndCanRerun() = withActivity(2.0) { activity ->
        repeat(2) {
            main { activity.startRun() }; validate(activity, 30_000); release(activity)
        }
    }

    @Test fun replacingRunRejectsOldCallbacksWithoutLosingNewCounts() = withActivity(2.0) { activity ->
        main { activity.startRun() }; Thread.sleep(70)
        main { activity.startRun() }; validate(activity, 30_000); release(activity)
    }

    /** Opt-in real 38s UI measurement; normal CI runs the bounded functional checks above. */
    @Test fun measureUniformLargeMessageThreeRuns() {
        assumeTrue(InstrumentationRegistry.getArguments().getString("measureLargeMessage") == "true")
        withActivity(38.0) { activity ->
            repeat(4) { index -> // Calibration, then three timed runs.
                main { activity.startRun() }
                validate(activity, 60_000)
                if (index > 0) assertTrue(main { activity.lastReport!!.getBoolean("calibratedPlayback") })
                release(activity)
            }
        }
    }
}
