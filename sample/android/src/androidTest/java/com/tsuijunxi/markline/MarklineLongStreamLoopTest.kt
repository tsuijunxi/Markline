//
//  MarklineLongStreamLoopTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.animation.ValueAnimator
import android.app.Activity
import android.app.Application
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Color
import android.graphics.Rect
import android.net.Uri
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Base64
import android.util.Log
import android.util.TypedValue
import android.view.Choreographer
import android.view.InputDevice
import android.view.MotionEvent
import android.view.PixelCopy
import android.view.View
import android.view.ViewGroup
import android.view.ViewTreeObserver
import android.view.WindowManager
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.ScrollView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.IImageLoader
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.api.MarklineAccessibilityRole
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.api.MarklinePlaybackView
import com.tsuijunxi.markline.api.MarklineStream
import com.tsuijunxi.markline.api.MarklineStreamRenderStatus
import com.tsuijunxi.markline.api.MarklineStreamUpdate
import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.charset.CodingErrorAction
import java.security.MessageDigest
import java.text.Normalizer
import java.util.concurrent.Callable
import java.util.concurrent.CountDownLatch
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.ExecutionException
import java.util.concurrent.FutureTask
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.math.abs
import kotlin.math.roundToInt

/** Run this long suite separately from the static corpus, using the same test-APK assets. */
@RunWith(AndroidJUnit4::class)
class MarklineLongStreamLoopTest {
    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val assets get() = instrumentation.context.assets
    private val density get() = instrumentation.targetContext.resources.displayMetrics.density

    @Test fun testStreamingCorpusLoop() {
        check(Looper.myLooper() != Looper.getMainLooper())
        val arguments = InstrumentationRegistry.getArguments()
        val rounds = (arguments.getString("rounds") ?: "2").toInt()
        require(rounds > 0) { "rounds must be positive" }
        val rawSizes = arguments.getString("chunkSizes") ?: "[257,1024]"
        val sizes = if (rawSizes.trim().startsWith("[")) JSONArray(rawSizes).let { values -> (0 until values.length()).map { values.getInt(it) } } else rawSizes.split(',').map { it.trim().toInt() }
        require(sizes.isNotEmpty() && sizes.all { it > 0 }) { "chunkSizes must contain positive UTF-16 lengths" }
        val manifest = JSONObject(readUtf8(assetBytes(arguments.getString("corpusManifest") ?: "manifest.json")))
        check(manifest.getInt("schemaVersion") == 1 && manifest.getInt("width") == 360 && manifest.getInt("fontSize") == 16) { "Unsupported corpus manifest" }
        val cases = manifest.getJSONArray("cases")
        check(cases.length() == 20) { "Expected 20 cases, found ${cases.length()}" }
        val ids = (0 until cases.length()).map { cases.getJSONObject(it).getString("id") }
        check(ids.distinct().size == ids.size && ids.all { it.matches(Regex("[A-Za-z0-9][A-Za-z0-9._-]*")) }) { "Unsafe or duplicate case IDs" }
        val selectedIds = arguments.getString("caseIds")?.split(',')?.map { it.trim() }?.toSet()
        require(selectedIds == null || (selectedIds.isNotEmpty() && ids.containsAll(selectedIds))) { "caseIds must name existing corpus cases" }
        val root = outputRoot()
        val errors = mutableListOf<String>()
        val summary = JSONArray()
        val activity = launch()
        val started = SystemClock.elapsedRealtime()
        try {
            for (round in 0 until rounds) {
                // One chunk size per round: defaults run 40 cases, rather than a Cartesian product of 80.
                val chunkSize = sizes[round % sizes.size]
                val roundCases = JSONArray()
                val roundRoot = File(root, "round-${(round + 1).toString().padStart(2, '0')}")
                directory(roundRoot)
                for (index in 0 until cases.length()) {
                    val fixture = cases.getJSONObject(index)
                    if (selectedIds != null && fixture.getString("id") !in selectedIds) continue
                    val caseErrors = CopyOnWriteArrayList<String>()
                    val result = runCase(activity, fixture, round + 1, chunkSize, File(roundRoot, fixture.getString("id")), caseErrors)
                    roundCases.put(result)
                    errors.addAll(caseErrors.map { "round=${round + 1} ${fixture.getString("id")}: $it" })
                    Log.i(TAG, "round=${round + 1} ${fixture.getString("id")} chunks=${result.optInt("chunkCount")} ms=${result.optLong("elapsedMs")} errors=${caseErrors.size}")
                }
                val roundResult = JSONObject().put("round", round + 1).put("chunkSize", chunkSize).put("cases", roundCases)
                writeJson(File(roundRoot, "results.json"), roundResult)
                summary.put(roundResult)
            }
        } finally {
            onMain { activity.finish() }
            writeJson(File(root, "results.json"), JSONObject().put("rounds", rounds).put("caseIds", selectedIds?.let { JSONArray(it.toList()) } ?: JSONObject.NULL).put("chunkSizes", JSONArray(sizes)).put("elapsedMs", SystemClock.elapsedRealtime() - started).put("results", summary).put("errors", JSONArray(errors)))
        }
        assertTrue("Streaming corpus failed; artifacts=$root\n${errors.joinToString("\n")}", errors.isEmpty())
    }

    @Test fun testReplaceAndCancelDuringPlayback() {
        val activity = launch()
        val root = File(outputRoot(), "controls")
        directory(root)
        val failures = mutableListOf<String>()
        try {
            for (name in listOf("replace", "cancel")) {
                val errors = CopyOnWriteArrayList<String>()
                val folder = File(root, name)
                directory(folder)
                val result = JSONObject().put("operation", name)
                record(name, errors) { if (name == "replace") checkReplace(activity, folder, result, errors) else checkCancel(activity, folder, result, errors) }
                result.put("errors", JSONArray(errors))
                writeJson(File(folder, "result.json"), result)
                failures.addAll(errors.map { "$name: $it" })
            }
        } finally { onMain { activity.finish() } }
        assertTrue("Replace/cancel failed; artifacts=$root\n${failures.joinToString("\n")}", failures.isEmpty())
    }

    @Test fun testLinkedImageResourceAndHref() {
        val activity = launch()
        val folder = File(outputRoot(), "controls/linked-image")
        directory(folder)
        val errors = CopyOnWriteArrayList<String>()
        val result = JSONObject()
        val evidence = JSONArray()
        val started = SystemClock.elapsedRealtime()
        val deadline = started + CASE_TIMEOUT_MS
        val previous = requireNotNull(MarklineEngine.getImageLoader())
        val offline = OfflineImages("linked-image.md", errors)
        var host: Host? = null
        var baseline: MarklineDocument? = null
        var stream: MarklineStream? = null
        try {
            onMain { MarklineEngine.registerImageLoader(offline) }
            record("stream linked image", errors) {
                requireClock()
                val expectedImage = offline.prepare(MarklineCorpusImageProbe.IMAGE_URL)
                val expected = buildReference(activity, MarklineCorpusImageProbe.LINKED_SOURCE, offline, deadline)
                baseline = expected
                val mounted = mount(activity)
                host = mounted
                awaitLayout(mounted.scroll, deadline)
                onMain { mounted.playback.playbackRate = FAST_RATE }
                val session = MarklineStream(param(""))
                stream = session
                fun accept(delivery: Delivery): MarklineDocument {
                    val update = delivery.update
                    var transferred = false
                    try {
                        check(update.published)
                        val document = requireNotNull(update.document)
                        check(document.preparePlayback())
                        onMain { transferred = mounted.playback.applyStreamUpdate(update) }
                        check(transferred)
                        return document
                    } finally { if (!transferred) update.document?.close() }
                }
                chunks(MarklineCorpusImageProbe.LINKED_SOURCE, 17).forEach { part -> accept(request(deadline) { session.appendChunk(part, it) }) }
                val final = accept(request(deadline) { session.finish(it) })
                val sha = sha256(MarklineCorpusImageProbe.LINKED_SOURCE.toByteArray(Charsets.UTF_8))
                val actual = snapshot(activity, "linked-image", sha, final, errors)
                compareSnapshots(snapshot(activity, "linked-image", sha, expected, errors), actual, errors)
                waitUntil("Linked image stream did not complete", deadline) { onMain { mounted.playback.isPlaybackComplete } }
                awaitFrames(mounted.scroll, deadline)
                val resource = MarklineCorpusImageProbe.read(activity, final, mounted.playback.contentView).single()
                check(resource.url == MarklineCorpusImageProbe.IMAGE_URL) { "Stream image resource URL was replaced by its link href: ${resource.url}" }
                waitUntil("Stream linked fixture was not loaded", deadline) { MarklineCorpusImageProbe.isVisibleLoaded(resource, expectedImage.bitmap) }
                result.put("linkedImage", MarklineCorpusImageProbe.clickLinkedImage(mounted.playback.contentView, final, resource, MarklineCorpusImageProbe.LINKED_HREF, expectedImage.bitmap))
                screenshot(mounted, File(folder, "linked-loaded.png"), evidence, started, false)
                actual.put("images", MarklineCorpusImageProbe.export(activity, final, mounted.playback.contentView))
                writeJson(File(folder, "native.json"), actual)
            }
        } finally {
            stream?.close()
            onMain { host?.playback?.release(); activity.finish() }
            baseline?.close()
            onMain { MarklineEngine.registerImageLoader(previous); offline.recycle() }
            result.put("screenshots", evidence).put("errors", JSONArray(errors)).put("elapsedMs", SystemClock.elapsedRealtime() - started)
            writeJson(File(folder, "result.json"), result)
        }
        assertTrue("Stream linked image regression failed; artifacts=$folder\n${errors.joinToString("\n")}", errors.isEmpty())
    }

    private fun runCase(activity: Activity, fixture: JSONObject, round: Int, chunkSize: Int, folder: File, errors: MutableList<String>): JSONObject {
        directory(folder)
        val started = SystemClock.elapsedRealtime()
        val deadline = started + CASE_TIMEOUT_MS
        val id = fixture.getString("id")
        val revisions = JSONArray()
        val frames = JSONArray()
        val evidence = JSONArray()
        val result = JSONObject().put("id", id).put("round", round).put("chunkSize", chunkSize).put("revisions", revisions).put("frames", frames).put("screenshots", evidence)
        var stream: MarklineStream? = null
        var baseline: MarklineDocument? = null
        var host: Host? = null
        var sampler: FrameSampler? = null
        val previousLoader = requireNotNull(MarklineEngine.getImageLoader()) { "Sample image loader was not registered" }
        val offline = OfflineImages(fixture.getString("markdown"), errors)
        try {
            record("corpus case", errors) {
                requireClock()
                val bytes = assetBytes(fixture.getString("markdown"))
                val source = readUtf8(bytes)
                val sha = sha256(bytes)
                result.put("sourceSha256", sha)
                check(sha == fixture.getString("sha256")) { "Source SHA-256 mismatch" }
                check(bytes.size in 8192..16384) { "Source is not 8-16 KiB: ${bytes.size}" }
                onMain { MarklineEngine.registerImageLoader(offline) }
                val staticDocument = buildReference(activity, source, offline, deadline)
                baseline = staticDocument
                val expected = snapshot(activity, id, sha, staticDocument, errors)
                writeJson(File(folder, "static-native.json"), expected)
                val mounted = mount(activity)
                host = mounted
                awaitLayout(mounted.scroll, deadline)
                val monitor = onMain { FrameSampler(mounted, frames, errors).also { it.start() } }
                sampler = monitor
                val session = MarklineStream(param(""))
                stream = session
                val parts = chunks(source, chunkSize)
                check(parts.joinToString("") == source) { "Chunking changed the source" }
                result.put("chunkCount", parts.size)
                var lastRevision = 0L
                var pausedState: State? = null
                var pauseComplete = false
                var gestureComplete = false
                var finalDocument: MarklineDocument? = null
                fun accept(delivery: Delivery, operation: String, sourceEnd: Int) {
                    val update = delivery.update
                    var transferred = false
                    try {
                        val entry = revisionJson(delivery, operation, sourceEnd, started)
                        revisions.put(entry)
                        check(update.published) { "$operation failed: ${update.status}" }
                        check(delivery.requestedRevision > lastRevision && update.revision == delivery.requestedRevision) { "Out-of-order callback requested=${delivery.requestedRevision} delivered=${update.revision} previous=$lastRevision" }
                        check(update.final == (operation == "finish")) { "Unexpected final flag for $operation" }
                        val document = requireNotNull(update.document)
                        check(document.getWidth() == 360 && document.getHeight() >= 0) { "Invalid publication geometry" }
                        check(document.preparePlayback()) { "preparePlayback failed" }
                        if (update.final) {
                            val actual = snapshot(activity, id, sha, document, errors)
                            compareSnapshots(expected, actual, errors)
                            writeJson(File(folder, "native.json"), actual)
                            finalDocument = document
                        }
                        onMain {
                            val before = mounted.playback.displayHeight
                            transferred = mounted.playback.applyStreamUpdate(update)
                            entry.put("accepted", transferred).put("displayHeightBefore", finite(before)).put("displayHeightAfter", finite(mounted.playback.displayHeight))
                            if (transferred) monitor.acceptedRevision = update.revision
                        }
                        check(transferred) { "Player rejected published revision ${update.revision}" }
                        lastRevision = update.revision
                    } finally { if (!transferred) update.document?.close() }
                }
                fun exercisePlayback() {
                    if (!pauseComplete && pausedState != null) {
                        val paused = requireNotNull(pausedState)
                        Thread.sleep(100)
                        val current = onMain { state(mounted) }
                        expect(current.playing && current.paused && current.text == paused.text && abs(current.height - paused.height) < 0.01f, "Paused playback changed while another revision was published", errors)
                        screenshot(mounted, File(folder, "playback-paused-append.png"), evidence, started, true)
                        onMain { mounted.playback.playbackPaused = false }
                        waitUntil("Playback did not advance after resume", minOf(deadline, SystemClock.elapsedRealtime() + 3_000L)) {
                            onMain { state(mounted).let { !it.playing || it.text != paused.text || it.height > paused.height + 0.01f } }
                        }
                        screenshot(mounted, File(folder, "playback-resumed.png"), evidence, started, false)
                        onMain { mounted.playback.playbackRate = FAST_RATE }
                        result.put("pauseResumeVerified", true)
                        pauseComplete = true
                    } else if (!pauseComplete && onMain { mounted.playback.isPlaying }) {
                        waitUntil("No visible progressive frame", minOf(deadline, SystemClock.elapsedRealtime() + 2_000L)) {
                            onMain { !mounted.playback.isPlaying || (mounted.playback.contentDescription?.isNotEmpty() == true && mounted.playback.displayHeight > 0f) }
                        }
                        if (!onMain { mounted.playback.isPlaying }) return
                        val paused = onMain {
                            check(mounted.playback.isPlaying) { "Initial content completed before an intermediate frame was captured" }
                            mounted.playback.playbackPaused = true
                            state(mounted)
                        }
                        awaitFrames(mounted.scroll, deadline)
                        screenshot(mounted, File(folder, "playback-early.png"), evidence, started, true)
                        pausedState = paused
                    }
                    if (pauseComplete && !gestureComplete && onMain { maxScroll(mounted) > 48f * density }) {
                        gesture(mounted, result, deadline, errors)
                        gestureComplete = true
                    }
                }
                var sourceEnd = 0
                for (part in parts) {
                    checkTime(deadline)
                    sourceEnd += part.length
                    accept(request(deadline) { callback -> session.appendChunk(part, callback) }, "append", sourceEnd)
                    exercisePlayback()
                }
                expect(session.content == source, "Stream accumulated source differs from fixture", errors)
                accept(request(deadline) { callback -> session.finish(callback) }, "finish", sourceEnd)
                expect(session.isClosed, "finish() did not close stream input", errors)
                exercisePlayback()
                check(pauseComplete) { "No pause/resume cycle occurred" }
                onMain { mounted.playback.playbackRate = FAST_RATE; mounted.playback.playbackPaused = false }
                waitUntil("Final revision did not finish with the real clock", deadline) { onMain { mounted.playback.isPlaybackComplete } }
                awaitFrames(mounted.scroll, deadline)
                val final = requireNotNull(finalDocument)
                check(final.getDocumentGeneration() != 0L) { "Final accepted document was released before completion" }
                onMain {
                    expect(mounted.completions == 1, "Expected one final completion, got ${mounted.completions}", errors)
                    expect(abs(mounted.playback.displayHeight - final.getHeight()) <= 1f, "Completed displayHeight differs from final document", errors)
                }
                val endSentinel = verifySentinels(mounted, fixture.getJSONArray("sentinels"), final, errors)
                val expectedSuffix = normalize(expected.getString("text")).takeLast(32)
                onMain {
                    val content = mounted.playback.contentView
                    try {
                        expect(content.selectAllText(), "Completed content cannot be selected", errors)
                        expect(normalize(content.selectedText).endsWith(expectedSuffix), "Completed playback does not reveal the full-build text suffix", errors)
                    } finally {
                        content.cancelSelection()
                    }
                }
                result.put("endSentinel", endSentinel)
                if (!gestureComplete) { gesture(mounted, result, deadline, errors); gestureComplete = true }
                for ((name, fraction) in listOf("top" to 0.0, "middle" to 0.5, "bottom" to 1.0)) {
                    onMain { mounted.scroll.scrollTo(0, (maxScroll(mounted) * fraction).roundToInt()) }
                    awaitFrames(mounted.scroll, deadline)
                    if (name == "bottom") {
                        val endFragments = final.findText(endSentinel).flatMap { it.fragments }
                        val visible = onMain {
                            val top = mounted.scroll.scrollY / density
                            val bottom = top + mounted.scroll.height / density
                            endFragments.any { it.y + it.height > top && it.y < bottom }
                        }
                        expect(visible, "END sentinel is outside the final bottom viewport", errors)
                        result.put("endVisibleAtBottom", visible)
                    }
                    screenshot(mounted, File(folder, "final-$name.png"), evidence, started, false)
                }
                verifyImages(activity, mounted, final, offline, folder, evidence, started, deadline)
                onMain {
                    monitor.stop()
                    expect(monitor.partialFrames >= 2 && monitor.distinctPartialFrames >= 2, "Insufficient real progressive frames: partial=${monitor.partialFrames} distinct=${monitor.distinctPartialFrames}", errors)
                    result.put("partialFrames", monitor.partialFrames).put("distinctPartialFrames", monitor.distinctPartialFrames).put("completionCount", mounted.completions)
                }
                checkTime(deadline)
                result.put("complete", true).put("gestureVerified", gestureComplete).put("imageFixtures", offline.report())
            }
        } finally {
            if (errors.isNotEmpty() && host != null) record("failure screenshot", errors) { screenshot(requireNotNull(host), File(folder, "failure.png"), evidence, started, false) }
            record("stop frame sampling", errors) { onMain { sampler?.stop() } }
            record("close stream", errors) { stream?.close() }
            record("release player", errors) { onMain { host?.playback?.release(); activity.setContentView(FrameLayout(activity)) } }
            record("close static document", errors) { baseline?.close() }
            onMain { MarklineEngine.registerImageLoader(previousLoader); offline.recycle() }
            result.put("elapsedMs", SystemClock.elapsedRealtime() - started).put("errors", JSONArray(errors))
            writeJson(File(folder, "result.json"), result)
        }
        return result
    }

    private fun checkReplace(activity: Activity, folder: File, result: JSONObject, errors: MutableList<String>) {
        val started = SystemClock.elapsedRealtime()
        val deadline = started + CASE_TIMEOUT_MS
        val host = mount(activity)
        val stream = MarklineStream(param(""))
        val revisions = JSONArray()
        val screenshots = JSONArray()
        val owned = mutableListOf<MarklineDocument>()
        result.put("revisions", revisions).put("screenshots", screenshots)
        fun publish(operation: String, replacing: Boolean, submit: ((MarklineStreamUpdate) -> Unit) -> Long): MarklineStreamUpdate {
            val delivered = request(deadline, submit)
            revisions.put(revisionJson(delivered, operation, stream.content.length, started))
            val update = delivered.update
            check(update.published) { "$operation: ${update.status}" }
            val document = requireNotNull(update.document)
            var accepted = false
            try {
                check(document.preparePlayback())
                onMain { accepted = host.playback.applyStreamUpdate(update, replacing) }
                check(accepted) { "$operation rejected by player" }
                owned.add(document)
                return update
            } finally { if (!accepted) document.close() }
        }
        try {
            requireClock()
            awaitLayout(host.scroll, deadline)
            val first = publish("append", false) { stream.appendChunk(controlText("REPLACE_OLD", 80), it) }
            waitUntil("Old text did not begin progressive playback", deadline) { onMain { host.playback.isPlaying && host.playback.contentDescription?.isNotEmpty() == true } }
            onMain { host.playback.playbackPaused = true }
            val pending = publish("append-pending", false) { stream.appendChunk("\n\n" + controlText("OLD_PENDING", 40), it) }
            expect(requireNotNull(first.document).getDocumentGeneration() != 0L && requireNotNull(pending.document).getDocumentGeneration() != 0L, "Current/pending documents were not retained before replacement", errors)
            awaitFrames(host.scroll, deadline)
            screenshot(host, File(folder, "before-replace.png"), screenshots, started, true)
            val replacement = controlText("REPLACE_NEW", 50) + "\n\nREPLACE_END\n"
            val staleDone = CountDownLatch(1)
            var staleRevision = 0L
            var staleSourceEnd = 0
            var staleResult: JSONObject? = null
            val staleStarted = SystemClock.elapsedRealtime()
            val next = publish("replace", true) { replacementCallback ->
                onMain {
                    staleRevision = stream.appendChunk("\n\nREPLACE_SUPERSEDED_APPEND") { update ->
                        try { staleResult = revisionJson(Delivery(staleRevision, update, SystemClock.elapsedRealtime() - staleStarted), "append-superseded-by-replace", staleSourceEnd, started).put("hadDocument", update.document != null) }
                        finally { update.document?.close(); staleDone.countDown() }
                    }
                    staleSourceEnd = stream.content.length
                    stream.replaceContent(replacement, replacementCallback)
                }
            }
            check(staleDone.await(minOf(CHUNK_TIMEOUT_MS, remaining(deadline)), TimeUnit.MILLISECONDS)) { "Superseded append callback never completed" }
            val stale = requireNotNull(staleResult)
            revisions.put(stale)
            expect(stale.getString("status") == MarklineStreamRenderStatus.STALE.name && !stale.getBoolean("hadDocument"), "replaceContent did not invalidate its outstanding append callback: $stale", errors)
            expect(requireNotNull(first.document).getDocumentGeneration() == 0L && requireNotNull(pending.document).getDocumentGeneration() == 0L, "Replacement did not release old current/pending documents", errors)
            val beforeStale = onMain { state(host) }
            onMain {
                expect(!host.playback.applyStreamUpdate(next.copy(revision = next.revision - 1)), "Player accepted an older revision", errors)
                expect(state(host) == beforeStale, "Rejected stale update changed playback", errors)
            }
            val empty = publish("replace-empty", true) { stream.replaceContent("", it) }
            expect(requireNotNull(next.document).getDocumentGeneration() == 0L, "Empty replacement retained old document", errors)
            onMain { expect(!host.playback.isPlaying && host.playback.displayHeight == 0f, "Empty replacement did not clear presentation", errors) }
            val restored = publish("replace-restored", true) { stream.replaceContent(replacement, it) }
            expect(requireNotNull(empty.document).getDocumentGeneration() == 0L, "Restoring replacement retained empty document", errors)
            val final = publish("finish", false) { stream.finish(it) }
            val expected = requireNotNull(MarklineEngine.buildDocument(param(replacement)))
            try {
                val actual = snapshot(activity, "replace", sha256(replacement.toByteArray(Charsets.UTF_8)), requireNotNull(final.document), errors)
                compareSnapshots(snapshot(activity, "replace", actual.getString("sourceSha256"), expected, errors), actual, errors)
                writeJson(File(folder, "native.json"), actual)
            } finally { expected.close() }
            onMain { host.playback.playbackRate = FAST_RATE; host.playback.playbackPaused = false }
            waitUntil("Replacement never completed", deadline) { onMain { host.playback.isPlaybackComplete } }
            onMain {
                expect(host.playback.contentView.highlightText("REPLACE_END") > 0, "Replacement END not displayed", errors)
                expect(host.playback.contentView.highlightText("REPLACE_OLD") == 0 && host.playback.contentView.highlightText("OLD_PENDING") == 0, "Replaced text is still in the displayed document", errors)
                host.playback.contentView.clearSearchHighlights()
                expect(host.completions == 1, "Replacement completion count=${host.completions}", errors)
            }
            expect(requireNotNull(restored.document).getDocumentGeneration() == 0L, "Finished replacement did not release previous current document", errors)
            onMain { host.scroll.scrollTo(0, maxScroll(host)) }
            awaitFrames(host.scroll, deadline)
            screenshot(host, File(folder, "replacement-final.png"), screenshots, started, false)
            result.put("complete", true).put("completionCount", onMain { host.completions })
        } catch (error: Exception) {
            recordFailure("replace playback", error, errors)
        } finally {
            if (errors.isNotEmpty()) record("replace failure screenshot", errors) { screenshot(host, File(folder, "failure.png"), screenshots, started, false) }
            stream.close()
            onMain { host.playback.release(); activity.setContentView(FrameLayout(activity)) }
            expect(owned.all { it.getDocumentGeneration() == 0L }, "Replacement leaked an accepted document", errors)
            result.put("elapsedMs", SystemClock.elapsedRealtime() - started)
        }
    }

    private fun checkCancel(activity: Activity, folder: File, result: JSONObject, errors: MutableList<String>) {
        val started = SystemClock.elapsedRealtime()
        val deadline = started + CASE_TIMEOUT_MS
        val host = mount(activity)
        val stream = MarklineStream(param(""))
        val revisions = JSONArray()
        val evidence = JSONArray()
        var acceptedDocument: MarklineDocument? = null
        result.put("revisions", revisions).put("screenshots", evidence)
        try {
            requireClock()
            awaitLayout(host.scroll, deadline)
            val first = request(deadline) { stream.appendChunk(controlText("CANCEL_ACCEPTED", 60), it) }
            revisions.put(revisionJson(first, "append", stream.content.length, started))
            check(first.update.published)
            val document = requireNotNull(first.update.document)
            document.preparePlayback()
            var transferred = false
            try { onMain { transferred = host.playback.applyStreamUpdate(first.update) }; check(transferred) } finally { if (!transferred) document.close() }
            acceptedDocument = document
            waitUntil("Cancel baseline never began playback", deadline) { onMain { host.playback.isPlaying && host.playback.contentDescription?.isNotEmpty() == true } }
            onMain { host.playback.playbackPaused = true }
            val stable = onMain { state(host) }
            val cancelled = request(deadline) { callback ->
                // Both calls run in one main dispatch, so the queued publication cannot reach its callback before cancellation.
                onMain { val revision = stream.appendChunk(controlText("CANCEL_IN_FLIGHT", 100), callback); stream.cancel(); revision }
            }
            revisions.put(revisionJson(cancelled, "append-then-cancel", stream.content.length, started))
            try {
                expect(cancelled.update.status == MarklineStreamRenderStatus.STALE || cancelled.update.status == MarklineStreamRenderStatus.CLOSED, "Cancelled callback status=${cancelled.update.status}", errors)
                expect(cancelled.update.document == null && !cancelled.update.published, "Cancelled callback published a document", errors)
            } finally { cancelled.update.document?.close() }
            expect(stream.isClosed, "cancel() did not close input", errors)
            val cancelledContent = stream.content
            for (operation in listOf("append", "replace", "finish")) {
                val rejected = request(deadline) { callback ->
                    when (operation) {
                        "append" -> stream.appendChunk("REJECTED_APPEND", callback)
                        "replace" -> stream.replaceContent("REJECTED_REPLACE", callback)
                        else -> stream.finish(callback)
                    }
                }
                revisions.put(revisionJson(rejected, "after-cancel-$operation", stream.content.length, started))
                try { expect(rejected.requestedRevision == 0L && rejected.update.status == MarklineStreamRenderStatus.CLOSED && rejected.update.document == null, "$operation was not rejected after cancel", errors) } finally { rejected.update.document?.close() }
            }
            expect(stream.content == cancelledContent, "Rejected requests modified cancelled source", errors)
            stream.close()
            expect(document.getDocumentGeneration() != 0L, "Closing stream invalidated an accepted view-owned document", errors)
            Thread.sleep(100)
            onMain { expect(state(host) == stable && host.completions == 0, "Cancelled/late callbacks changed paused presentation or signalled completion", errors) }
            awaitFrames(host.scroll, deadline)
            screenshot(host, File(folder, "cancelled-paused.png"), evidence, started, true)
            onMain { host.playback.playbackRate = FAST_RATE; host.playback.playbackPaused = false }
            waitUntil("Accepted prefix did not drain after cancel", deadline) { onMain { !host.playback.isPlaying } }
            onMain {
                expect(!host.playback.isPlaybackComplete && host.completions == 0, "Cancelled nonfinal source reported final completion", errors)
                expect(host.playback.contentView.highlightText("CANCEL_ACCEPTED") > 0 && host.playback.contentView.highlightText("CANCEL_IN_FLIGHT") == 0, "Cancelled source replaced the accepted prefix", errors)
                host.playback.contentView.clearSearchHighlights()
            }
            result.put("complete", true).put("completionCount", onMain { host.completions })
        } catch (error: Exception) {
            recordFailure("cancel playback", error, errors)
        } finally {
            if (errors.isNotEmpty()) record("cancel failure screenshot", errors) { screenshot(host, File(folder, "failure.png"), evidence, started, false) }
            stream.close()
            onMain { host.playback.release(); activity.setContentView(FrameLayout(activity)) }
            expect((acceptedDocument?.getDocumentGeneration() ?: 0L) == 0L, "Player release retained the cancelled session's document", errors)
            result.put("elapsedMs", SystemClock.elapsedRealtime() - started)
        }
    }

    private data class Delivery(val requestedRevision: Long, val update: MarklineStreamUpdate, val elapsedMs: Long)

    private fun request(deadline: Long, submit: ((MarklineStreamUpdate) -> Unit) -> Long): Delivery {
        checkTime(deadline)
        val started = SystemClock.elapsedRealtime()
        val lock = Any()
        val latch = CountDownLatch(1)
        var abandoned = false
        var result: MarklineStreamUpdate? = null
        val requested = submit { update ->
            synchronized(lock) {
                if (abandoned) update.document?.close() else result = update
                latch.countDown()
            }
        }
        val completed = try { latch.await(minOf(CHUNK_TIMEOUT_MS, remaining(deadline)), TimeUnit.MILLISECONDS) } catch (error: Exception) {
            synchronized(lock) { abandoned = true; result?.document?.close(); result = null }
            throw error
        }
        if (!completed) {
            synchronized(lock) { abandoned = true; result?.document?.close(); result = null }
            throw IllegalStateException("Revision $requested callback timed out after ${SystemClock.elapsedRealtime() - started}ms")
        }
        return synchronized(lock) { Delivery(requested, requireNotNull(result), SystemClock.elapsedRealtime() - started) }
    }

    private fun revisionJson(delivery: Delivery, operation: String, sourceEnd: Int, started: Long): JSONObject {
        val update = delivery.update
        val document = update.document
        val result = JSONObject().put("operation", operation).put("requestedRevision", delivery.requestedRevision).put("revision", update.revision).put("status", update.status.name).put("final", update.final).put("sourceEndUtf16", sourceEnd).put("elapsedMs", SystemClock.elapsedRealtime() - started).put("callbackMs", delivery.elapsedMs).put("documentHeight", document?.getHeight() ?: JSONObject.NULL).put("documentWidth", document?.getWidth() ?: JSONObject.NULL)
        update.profile?.let { profile -> result.put("profile", JSONObject().put("parseMode", profile.parseMode.name).put("inputBytes", profile.inputBytes).put("parsedBytes", profile.parsedBytes).put("parseMs", profile.parseDurationMillis).put("layoutMs", profile.layoutDurationMillis).put("totalMs", profile.totalDurationMillis).put("fallbackReason", profile.fallbackReason)) }
        return result
    }

    private data class State(val height: Float, val text: String, val playing: Boolean, val paused: Boolean)

    private fun state(host: Host): State = State(host.playback.displayHeight, host.playback.contentDescription?.toString().orEmpty(), host.playback.isPlaying, host.playback.playbackPaused)

    private inner class FrameSampler(private val host: Host, private val output: JSONArray, private val errors: MutableList<String>) : Choreographer.FrameCallback {
        var acceptedRevision = 0L
        var partialFrames = 0
        var distinctPartialFrames = 0
        private var active = false
        private var previousHeight: Float? = null
        private var previousWidth = 0
        private var previousText: String? = null
        private var started = 0L

        fun start() { active = true; started = SystemClock.elapsedRealtime(); Choreographer.getInstance().postFrameCallback(this) }
        fun stop() { active = false; Choreographer.getInstance().removeFrameCallback(this) }
        override fun doFrame(frameTimeNanos: Long) {
            if (!active) return
            val view = host.playback
            val height = view.displayHeight
            val text = view.contentDescription?.toString()
            val width = view.width
            expect(height.isFinite() && height >= 0f, "Nonfinite/negative playback displayHeight=$height", errors)
            val previous = previousHeight
            // Publication documentHeight may shrink when a Markdown suffix resolves. Only the actual same-width append presentation is constrained here.
            if (previous != null && previousWidth == width && width > 0) expect(height + 0.01f >= previous, "Append displayHeight regressed $previous -> $height at accepted revision=$acceptedRevision", errors)
            if (view.isPlaying && !text.isNullOrEmpty()) {
                partialFrames++
                if (text != previousText) distinctPartialFrames++
                previousText = text
            }
            output.put(JSONObject().put("elapsedMs", SystemClock.elapsedRealtime() - started).put("frameTimeNanos", frameTimeNanos).put("acceptedRevision", acceptedRevision).put("displayHeight", finite(height)).put("viewHeightPx", view.height).put("widthPx", width).put("scrollX", host.scroll.scrollX).put("scrollY", host.scroll.scrollY).put("playing", view.isPlaying).put("paused", view.playbackPaused).put("complete", view.isPlaybackComplete).put("revealedTextUtf16", text?.length ?: JSONObject.NULL).put("revealedTail", text?.takeLast(96) ?: JSONObject.NULL))
            previousHeight = height
            previousWidth = width
            Choreographer.getInstance().postFrameCallback(this)
        }
    }

    private class Host(val scroll: ScrollView, val playback: MarklinePlaybackView) { var completions = 0 }

    private fun mount(activity: Activity): Host = onMain {
        val playback = MarklinePlaybackView(activity)
        playback.playbackEnabled = true
        playback.playbackRate = 120.0
        val scroll = ScrollView(activity).apply {
            setBackgroundColor(Color.WHITE)
            isFillViewport = false
            isSmoothScrollingEnabled = false
            setPadding(0, 0, 0, 0)
            addView(playback, ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT))
        }
        val host = Host(scroll, playback)
        playback.playbackCompletionHandler = { host.completions++ }
        val root = FrameLayout(activity)
        root.setBackgroundColor(Color.WHITE)
        root.addView(scroll, FrameLayout.LayoutParams((360f * density).roundToInt(), (600f * density).roundToInt()))
        activity.setContentView(root)
        host
    }

    private fun gesture(host: Host, result: JSONObject, deadline: Long, errors: MutableList<String>) {
        awaitFrames(host.scroll, deadline)
        onMain { host.scroll.scrollTo(0, 0) }
        awaitFrames(host.scroll, deadline)
        check(onMain { maxScroll(host) > 20f * density }) { "No scrollable displayed content for gesture" }
        val location = onMain { IntArray(2).also { host.scroll.getLocationOnScreen(it) } }
        val bounds = onMain { host.scroll.width to host.scroll.height }
        val downTime = SystemClock.uptimeMillis()
        val x = location[0] + bounds.first * 0.5f
        val startY = location[1] + bounds.second * 0.8f
        val endY = location[1] + bounds.second * 0.25f
        for (step in 0..8) {
            val action = if (step == 0) MotionEvent.ACTION_DOWN else if (step == 8) MotionEvent.ACTION_UP else MotionEvent.ACTION_MOVE
            val event = MotionEvent.obtain(downTime, SystemClock.uptimeMillis(), action, x, startY + (endY - startY) * step / 8f, 0)
            event.source = InputDevice.SOURCE_TOUCHSCREEN
            try { instrumentation.sendPointerSync(event) } finally { event.recycle() }
            if (step < 8) Thread.sleep(18)
        }
        awaitFrames(host.scroll, deadline)
        val after = onMain { host.scroll.scrollY }
        expect(after > 0, "Real swipe did not scroll the mounted playback host", errors)
        result.put("gestureScrollY", after)
        // A new DOWN/CANCEL stops the fling so subsequent frame samples have predictable positions.
        onMain {
            val now = SystemClock.uptimeMillis()
            for (action in listOf(MotionEvent.ACTION_DOWN, MotionEvent.ACTION_CANCEL)) {
                val event = MotionEvent.obtain(now, now, action, bounds.first * 0.5f, bounds.second * 0.5f, 0)
                try { host.scroll.dispatchTouchEvent(event) } finally { event.recycle() }
            }
            host.scroll.scrollTo(0, maxScroll(host) / 2)
        }
    }

    private fun verifySentinels(host: Host, sentinels: JSONArray, document: MarklineDocument, errors: MutableList<String>): String {
        check(sentinels.length() > 0)
        val end = (0 until sentinels.length()).map { sentinels.getString(it) }.singleOrNull { it.contains("END") } ?: throw IllegalStateException("Fixture must declare exactly one END sentinel")
        val text = normalize(document.getRawContent().orEmpty())
        for (index in 0 until sentinels.length()) {
            val sentinel = sentinels.getString(index)
            expect(text.contains(normalize(sentinel)), "Final document missing sentinel $sentinel", errors)
            onMain { expect(host.playback.contentView.highlightText(sentinel) > 0, "Displayed final document missing sentinel $sentinel", errors); host.playback.contentView.clearSearchHighlights() }
        }
        // EOF-fallback fixtures deliberately place unfinished syntax after this marker.
        // Full semantic equality and the player's expected suffix are checked separately.
        val matches = document.findText(end)
        expect(matches.isNotEmpty() && matches.any { it.fragments.isNotEmpty() }, "END sentinel has no native geometry", errors)
        return end
    }

    private fun screenshot(host: Host, file: File, evidence: JSONArray, started: Long, requirePlaying: Boolean) {
        val deadline = SystemClock.elapsedRealtime() + 5_000L
        awaitFrames(host.scroll, deadline)
        val entry = onMain {
            check(host.scroll.isAttachedToWindow && host.scroll.width > 0 && host.scroll.height > 0)
            if (requirePlaying) check(host.playback.isPlaying && host.playback.contentDescription?.isNotEmpty() == true) { "Screenshot must contain a partially revealed document" }
            JSONObject().put("file", file.name).put("elapsedMs", SystemClock.elapsedRealtime() - started).put("displayHeight", finite(host.playback.displayHeight)).put("playing", host.playback.isPlaying).put("paused", host.playback.playbackPaused).put("complete", host.playback.isPlaybackComplete).put("scrollY", host.scroll.scrollY).put("revealedTail", host.playback.contentDescription?.toString()?.takeLast(96) ?: JSONObject.NULL).put("viewport", viewportState(host.scroll))
        }
        evidence.put(entry)
        // Frame settling and metadata collection have their own bounded waits.
        // Do not spend PixelCopy's callback budget before submitting its request.
        entry.put("copyStartedElapsedMs", SystemClock.elapsedRealtime() - started).put("copyBudgetMs", 5_000L)
        val (bitmap, metadata) = copyWindowViewport(host.scroll, SystemClock.elapsedRealtime() + 5_000L)
        try {
            entry.put("capture", metadata)
            onMain {
                entry.put("displayHeightAfterCapture", finite(host.playback.displayHeight)).put("playingAfterCapture", host.playback.isPlaying).put("elapsedMsAfterCapture", SystemClock.elapsedRealtime() - started)
                if (requirePlaying) check(host.playback.isPlaying) { "Playback completed before the intermediate window capture" }
            }
            file.outputStream().use { check(bitmap.compress(Bitmap.CompressFormat.PNG, 100, it)) }
            check(hasInk(bitmap)) { "Blank screenshot: ${file.name}" }
        } finally { bitmap.recycle() }
    }

    private fun copyWindowViewport(view: View, deadline: Long): Pair<Bitmap, JSONObject> {
        check(Looper.myLooper() != Looper.getMainLooper() && Build.VERSION.SDK_INT >= 26)
        val activity = requireNotNull(view.context as? Activity)
        val scroll = IntArray(2)
        val source = onMain {
            check(view.isAttachedToWindow && view.isShown && view.width == (360f * density).roundToInt() && view.height == (600f * density).roundToInt()) { "Invalid 360x600dp viewport: ${viewportState(view)}" }
            val position = IntArray(2)
            view.getLocationInWindow(position)
            scroll[0] = view.scrollX
            scroll[1] = view.scrollY
            val bounds = Rect(position[0], position[1], position[0] + view.width, position[1] + view.height)
            val decor = activity.window.decorView
            check(Rect(0, 0, decor.width, decor.height).contains(bounds)) { "Viewport $bounds does not fit window: ${viewportState(view)}" }
            bounds
        }
        val bitmap = Bitmap.createBitmap(source.width(), source.height(), Bitmap.Config.ARGB_8888)
        val done = CountDownLatch(1)
        val abandoned = AtomicBoolean(false)
        val recycled = AtomicBoolean(false)
        var submitted = false
        var status = PixelCopy.ERROR_UNKNOWN
        fun recycleOnce() { if (recycled.compareAndSet(false, true)) bitmap.recycle() }
        try {
            onMain {
                PixelCopy.request(activity.window, source, bitmap, { result ->
                    status = result
                    done.countDown()
                    if (abandoned.get()) recycleOnce()
                }, Handler(Looper.getMainLooper()))
                submitted = true
            }
            check(done.await(remaining(deadline), TimeUnit.MILLISECONDS)) { "PixelCopy callback timed out: $source" }
            check(status == PixelCopy.SUCCESS) { "PixelCopy failed status=$status rect=$source viewport=${onMain { viewportState(view) }}" }
            onMain { check(view.scrollX == scroll[0] && view.scrollY == scroll[1] && view.width == source.width() && view.height == source.height()) { "Viewport changed during PixelCopy: ${viewportState(view)}" } }
            return bitmap to JSONObject().put("method", "window-pixel-copy").put("pixelCopyStatus", status).put("windowLeft", source.left).put("windowTop", source.top).put("windowRight", source.right).put("windowBottom", source.bottom).put("scrollX", scroll[0]).put("scrollY", scroll[1])
        } catch (error: Exception) {
            // PixelCopy retains its destination until the callback, including after a timeout.
            abandoned.set(true)
            if (!submitted || done.count == 0L) recycleOnce()
            throw error
        }
    }

    private fun snapshot(activity: Activity, id: String, sha: String, document: MarklineDocument, errors: MutableList<String>): JSONObject {
        val nodes = document.getAccessibilityNodes()
        val headings = JSONArray()
        document.getHeadings().forEach { heading -> headings.put(JSONObject().put("title", heading.title).put("level", heading.level)); rect("heading", heading.x, heading.y, heading.width, heading.height, errors) }
        val codes = JSONArray()
        document.getCodeBlocks().forEach { codes.put(JSONObject().put("language", it.codeLanguage).put("text", it.codeText)) }
        val links = JSONArray()
        nodes.filter { it.role == MarklineAccessibilityRole.LINK }.forEach { links.put(JSONObject().put("text", it.label.orEmpty()).put("url", it.url.orEmpty())) }
        val tasks = JSONArray()
        nodes.filter { it.role == MarklineAccessibilityRole.TASK }.forEach { tasks.put(JSONObject().put("checked", it.checked)) }
        val images = MarklineCorpusImageProbe.export(activity, document)
        nodes.forEach { rect("a11y[${it.nodeId}]", it.x, it.y, it.width, it.height, errors) }
        val containers = JSONArray()
        document.getBlockContainers().forEach { container ->
            rect("container", container.x, container.y, container.viewportWidth, container.viewportHeight, errors)
            expect(container.contentWidth.isFinite() && container.contentHeight.isFinite(), "Nonfinite container content geometry", errors)
            containers.put(JSONObject().put("kind", container.kind.name).put("x", finite(container.x)).put("y", finite(container.y)).put("width", finite(container.viewportWidth)).put("height", finite(container.viewportHeight)).put("contentWidth", finite(container.contentWidth)))
        }
        expect(document.getWidth() == 360 && document.getHeight() > 0, "Final/static document has invalid dimensions", errors)
        return JSONObject().put("id", id).put("sourceSha256", sha).put("text", document.getRawContent().orEmpty()).put("headings", headings).put("codes", codes).put("links", links).put("tasks", tasks).put("images", images).put("height", document.getHeight()).put("width", document.getWidth()).put("containers", containers).put("errors", JSONArray(errors))
    }

    private fun compareSnapshots(expected: JSONObject, actual: JSONObject, errors: MutableList<String>) {
        compareText("final.text", expected.getString("text"), actual.getString("text"), errors)
        for (name in listOf("headings", "codes", "links", "tasks", "images", "containers")) {
            val left = expected.getJSONArray(name)
            val right = actual.getJSONArray(name)
            expect(left.length() == right.length(), "final.$name count expected=${left.length()} actual=${right.length()}", errors)
            for (index in 0 until minOf(left.length(), right.length())) {
                val a = left.getJSONObject(index)
                val b = right.getJSONObject(index)
                val keys = when (name) {
                    "headings" -> listOf("title", "level")
                    "codes" -> listOf("language", "text")
                    "links" -> listOf("text", "url")
                    "tasks" -> listOf("checked")
                    "images" -> listOf("alt", "url")
                    else -> listOf("kind")
                }
                for (key in keys) {
                    if (key in listOf("text", "title", "alt")) compareText("final.$name[$index].$key", a.getString(key), b.getString(key), errors)
                    else expect(Normalizer.normalize(a.get(key).toString(), Normalizer.Form.NFC) == Normalizer.normalize(b.get(key).toString(), Normalizer.Form.NFC), "final.$name[$index].$key expected=${a.get(key)} actual=${b.get(key)}", errors)
                }
            }
        }
    }

    private fun compareText(name: String, expected: String, actual: String, errors: MutableList<String>) {
        val a = normalize(expected)
        val b = normalize(actual)
        if (a == b) return
        val mismatch = (0 until minOf(a.length, b.length)).firstOrNull { a[it] != b[it] } ?: minOf(a.length, b.length)
        val start = (mismatch - 40).coerceAtLeast(0)
        errors.add("$name differs at UTF-16=$mismatch expectedLength=${a.length} actualLength=${b.length} expected=${a.substring(start, minOf(a.length, mismatch + 80))} actual=${b.substring(start, minOf(b.length, mismatch + 80))}")
    }

    private fun buildReference(activity: Activity, source: String, offline: OfflineImages, deadline: Long): MarklineDocument {
        val initial = requireNotNull(MarklineEngine.buildDocument(param(source)))
        try {
            if (MarklineCorpusImageProbe.owners(initial).isEmpty()) return initial
            MarklineCorpusImageProbe.warmup(activity, initial, deadline) { offline.prepare(it) }
            return requireNotNull(MarklineEngine.buildDocument(param(source))).also { initial.close() }
        } catch (error: Exception) { initial.close(); throw error }
    }

    private fun verifyImages(activity: Activity, host: Host, document: MarklineDocument, offline: OfflineImages, folder: File, evidence: JSONArray, started: Long, deadline: Long) {
        MarklineCorpusImageProbe.read(activity, document, host.playback.contentView).forEachIndexed { index, resource ->
            val expected = offline.prepare(resource.url)
            val y = MarklineCorpusImageProbe.documentY(resource, host.playback.contentView)
            onMain { host.scroll.scrollTo(0, (y * density).roundToInt().coerceAtLeast(0)) }
            awaitFrames(host.scroll, deadline)
            waitUntil("Actual fixture image[$index] is not visible", minOf(deadline, SystemClock.elapsedRealtime() + CHUNK_TIMEOUT_MS)) {
                MarklineCorpusImageProbe.isVisibleLoaded(resource, expected.bitmap)
            }
            screenshot(host, File(folder, "final-image-$index.png"), evidence, started, false)
        }
    }

    private data class FixtureImage(val sha256: String, val bitmap: Bitmap)

    private inner class OfflineImages(private val sourcePath: String, private val errors: MutableList<String>) : IImageLoader, IImageLoader.Cancellable {
        private val decoded = linkedMapOf<String, FixtureImage>()
        fun prepare(url: String): FixtureImage {
            check(Looper.myLooper() != Looper.getMainLooper())
            decoded[url]?.let { return it }
            val uri = Uri.parse(url)
            val bytes = when {
                uri.scheme == "data" -> {
                    val comma = url.indexOf(',')
                    require(comma > 0 && url.substring(0, comma).endsWith(";base64")) { "Image data must be base64 raster data" }
                    Base64.decode(url.substring(comma + 1), Base64.DEFAULT)
                }
                uri.scheme == "file" && uri.path.orEmpty().startsWith("/android_asset/") -> assetBytes(uri.path.orEmpty().removePrefix("/android_asset/"))
                uri.scheme == null -> {
                    val resolved = java.net.URI("file:///android_asset/$sourcePath").resolve(java.net.URI(url)).normalize()
                    require(resolved.path.startsWith("/android_asset/")) { "Image escapes corpus assets: $url" }
                    assetBytes(resolved.path.removePrefix("/android_asset/"))
                }
                else -> throw IOException("No offline asset mapping for image: ${url.take(200)}")
            }
            val bitmap = requireNotNull(BitmapFactory.decodeByteArray(bytes, 0, bytes.size, BitmapFactory.Options().apply { inScaled = false })) { "Invalid raster fixture: ${url.take(100)}" }
            check(bitmap.width > 0 && bitmap.height > 0 && hasInk(bitmap)) { "Blank fixture image: ${url.take(100)}" }
            return FixtureImage(sha256(bytes), bitmap).also { decoded[url] = it }
        }
        override fun load(imageview: ImageView, url: String, callback: IImageLoader.ILoadResult?) {
            check(Looper.myLooper() == Looper.getMainLooper())
            val image = decoded[url]
            if (image == null) { errors.add("Unprepared offline image ${url.take(200)}"); callback?.onLoadFailed(); return }
            imageview.setImageBitmap(image.bitmap)
            callback?.onLoadSuccess(image.bitmap.width, image.bitmap.height)
        }
        override fun cancel(imageview: ImageView) { imageview.setImageDrawable(null) }
        fun report(): JSONArray = JSONArray().also { output -> decoded.forEach { (url, image) -> output.put(JSONObject().put("url", url).put("sourceSha256", image.sha256).put("width", image.bitmap.width).put("height", image.bitmap.height)) } }
        fun recycle() { decoded.values.forEach { it.bitmap.recycle() }; decoded.clear() }
    }

    private fun chunks(source: String, size: Int): List<String> {
        val result = mutableListOf<String>()
        var offset = 0
        while (offset < source.length) {
            var end = (offset.toLong() + size).coerceAtMost(source.length.toLong()).toInt()
            if (end < source.length && Character.isHighSurrogate(source[end - 1]) && Character.isLowSurrogate(source[end])) { if (end - offset == 1) end++ else end-- }
            result.add(source.substring(offset, end))
            offset = end
        }
        return result
    }

    private fun launch(): Activity {
        MarklineEngine.init(instrumentation.targetContext.applicationContext as Application)
        val activity = instrumentation.startActivitySync(Intent(instrumentation.targetContext, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as Activity
        onMain { activity.window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON) }
        return activity
    }

    private fun requireClock() { onMain { check(Build.VERSION.SDK_INT >= 26) { "Streaming window capture requires API 26+ PixelCopy" }; check(ValueAnimator.areAnimatorsEnabled()) { "Enable emulator animator duration scale: SDK otherwise bypasses progressive playback" } } }

    private fun param(source: String): MarklineParam = MarklineParam(source, MLSize(360f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))

    private fun controlText(marker: String, rows: Int): String = "# $marker\n\n" + (0 until rows).joinToString("\n\n") { "$marker row $it contains native playback text, punctuation: [ok], and enough words to span several lines." }

    private fun maxScroll(host: Host): Int = (host.playback.height - host.scroll.height).coerceAtLeast(0)

    private fun awaitLayout(view: View, deadline: Long) {
        val layoutDeadline = minOf(deadline, SystemClock.elapsedRealtime() + 10_000L)
        val laidOut = CountDownLatch(1)
        val listener = ViewTreeObserver.OnGlobalLayoutListener { laidOut.countDown() }
        onMain { view.viewTreeObserver.addOnGlobalLayoutListener(listener); view.requestLayout(); view.invalidate() }
        try {
            check(laidOut.await(remaining(layoutDeadline), TimeUnit.MILLISECONDS)) { "No global layout: ${onMain { viewportState(view) }}" }
            onMain {
                val parent = view.parent as View
                check(parent.width >= (360f * density).roundToInt() && parent.height >= (600f * density).roundToInt()) { "Window cannot fit 360x600dp viewport: ${viewportState(view)}" }
            }
            var previous: List<Int>? = null
            var stableFrames = 0
            while (SystemClock.elapsedRealtime() < layoutDeadline) {
                awaitFrames(view, layoutDeadline)
                val geometry = onMain {
                    val visible = Rect()
                    if (view.isAttachedToWindow && view.isLaidOut && view.isShown && view.windowVisibility == View.VISIBLE && view.width == (360f * density).roundToInt() && view.height == (600f * density).roundToInt() && view.getGlobalVisibleRect(visible) && visible.width() == view.width && visible.height() == view.height) listOf(view.width, view.height, view.measuredWidth, view.measuredHeight) else null
                }
                stableFrames = if (geometry != null && geometry == previous) stableFrames + 1 else 0
                previous = geometry
                if (stableFrames >= 2) return
            }
            throw IllegalStateException("Viewport geometry did not settle: ${onMain { viewportState(view) }}")
        } finally { onMain { if (view.viewTreeObserver.isAlive) view.viewTreeObserver.removeOnGlobalLayoutListener(listener) } }
    }

    private fun viewportState(view: View): JSONObject {
        val hierarchy = JSONArray()
        var current: View? = view
        while (current != null) {
            val node = current
            hierarchy.put(JSONObject().put("class", node.javaClass.name).put("width", node.width).put("height", node.height).put("measuredWidth", node.measuredWidth).put("measuredHeight", node.measuredHeight).put("attached", node.isAttachedToWindow).put("laidOut", node.isLaidOut).put("layoutRequested", node.isLayoutRequested).put("shown", node.isShown).put("windowVisibility", node.windowVisibility).put("scrollY", node.scrollY))
            current = node.parent as? View
        }
        return JSONObject().put("hierarchy", hierarchy).put("density", density).put("logicalWidth", view.width / density).put("logicalHeight", view.height / density).put("windowFocus", view.hasWindowFocus()).put("displayState", view.display?.state ?: JSONObject.NULL)
    }

    private fun awaitFrames(view: View, deadline: Long) {
        val done = CountDownLatch(1)
        onMain { view.postOnAnimation { view.postOnAnimation { done.countDown() } } }
        check(done.await(minOf(3_000L, remaining(deadline)), TimeUnit.MILLISECONDS)) { "Rendered frame timeout" }
    }

    private fun waitUntil(message: String, deadline: Long, condition: () -> Boolean) {
        while (SystemClock.elapsedRealtime() < deadline) { if (condition()) return; Thread.sleep(15) }
        throw IllegalStateException(message)
    }

    private fun checkTime(deadline: Long) { check(SystemClock.elapsedRealtime() < deadline) { "Test operation exceeded deadline: now=${SystemClock.elapsedRealtime()}, deadline=$deadline" } }

    private fun remaining(deadline: Long): Long { checkTime(deadline); return (deadline - SystemClock.elapsedRealtime()).coerceAtLeast(1L) }

    private fun normalize(value: String): String = Normalizer.normalize(value, Normalizer.Form.NFC).filterNot { Character.isWhitespace(it) || Character.isSpaceChar(it) || it == '\u0085' }

    private fun finite(value: Float): Any = if (value.isFinite()) value else JSONObject.NULL

    private fun rect(name: String, x: Float, y: Float, width: Float, height: Float, errors: MutableList<String>) { expect(x.isFinite() && y.isFinite() && width.isFinite() && height.isFinite() && width >= 0f && height >= 0f, "$name invalid geometry ($x,$y,$width,$height)", errors) }

    private fun hasInk(bitmap: Bitmap): Boolean {
        val row = IntArray(bitmap.width)
        for (y in 0 until bitmap.height) { bitmap.getPixels(row, 0, bitmap.width, 0, y, bitmap.width, 1); if (row.any { Color.alpha(it) > 16 && (Color.red(it) < 240 || Color.green(it) < 240 || Color.blue(it) < 240) }) return true }
        return false
    }

    private fun assetBytes(path: String): ByteArray {
        require(path.isNotEmpty() && !path.startsWith('/') && !path.contains('\\') && path.split('/').none { it == ".." || it.isEmpty() }) { "Invalid asset path: $path" }
        return assets.open(path).use { it.readBytes() }
    }

    private fun readUtf8(bytes: ByteArray): String = Charsets.UTF_8.newDecoder().onMalformedInput(CodingErrorAction.REPORT).onUnmappableCharacter(CodingErrorAction.REPORT).decode(ByteBuffer.wrap(bytes)).toString()

    private fun sha256(bytes: ByteArray): String = MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it.toInt() and 255) }

    private fun outputRoot(): File = File(requireNotNull(instrumentation.targetContext.getExternalFilesDir(null)), "markline-corpus/stream").also { directory(it) }

    private fun directory(file: File) { check(file.isDirectory || file.mkdirs()) { "Cannot create $file" } }

    private fun writeJson(file: File, value: JSONObject) { file.writeText(value.toString(2), Charsets.UTF_8) }

    private fun expect(condition: Boolean, message: String, errors: MutableList<String>) { if (!condition) errors.add(message) }

    private fun record(stage: String, errors: MutableList<String>, block: () -> Unit) {
        try { block() } catch (error: Exception) { recordFailure(stage, error, errors) }
    }

    private fun recordFailure(stage: String, error: Exception, errors: MutableList<String>) {
        if (error is InterruptedException) { Thread.currentThread().interrupt(); throw error }
        errors.add("$stage: ${Log.getStackTraceString(error)}")
        Log.e(TAG, stage, error)
    }

    private fun <T> onMain(block: () -> T): T {
        val task = FutureTask(Callable<T> { block() })
        instrumentation.runOnMainSync(task)
        return try { task.get() } catch (error: ExecutionException) {
            when (val cause = requireNotNull(error.cause)) {
                is Error -> throw cause
                is Exception -> throw cause
                else -> throw IllegalStateException(cause)
            }
        }
    }

    companion object {
        private const val TAG = "MarklineLongStreamLoop"
        private const val CHUNK_TIMEOUT_MS = 10_000L
        private const val CASE_TIMEOUT_MS = 90_000L
        private const val FAST_RATE = 10_000.0
    }
}
