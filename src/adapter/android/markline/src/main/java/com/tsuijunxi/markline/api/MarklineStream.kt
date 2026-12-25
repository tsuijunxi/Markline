//
//  MarklineStream.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.runtime.MarklineDroppableTask
import com.tsuijunxi.markline.native_.runtime.MarklineLatestOnlyExecutor

import android.os.Handler
import android.os.Looper
import androidx.annotation.Keep
import com.tsuijunxi.markline.BuildConfig
import com.tsuijunxi.markline.native_.plugin.CustomElementProviderManager
import com.tsuijunxi.markline.native_.bridge.MarklineStreamProfileBridge
import java.io.Closeable

/** Result status: PUBLISHED carries a document; other statuses report why no document was delivered. */
enum class MarklineStreamRenderStatus { PUBLISHED, STALE, BUILD_FAILED, CLOSED, INVALID_REQUEST }
/** Construction policy; playback demand never suppresses ingestion, first content or finish. */
enum class MarklineStreamSchedulingPolicy { ADAPTIVE, COALESCED, PLAYBACK_BUFFERED }
/** Actual parse path: full, tail-only, unchanged baseline reuse, or full fallback. */
enum class MarklineStreamParseMode { FULL, INCREMENTAL, REUSED, FULL_FALLBACK }

/**
 * Build costs for one revision. Time fields use milliseconds; source lengths use UTF-8 bytes.
 * Detailed timings/buildMetrics are Debug-only; coarse scheduling durations remain available.
 * @property parseMode Parsing strategy actually used for this revision.
 * @property inputBytes Total accumulated source length in UTF-8 bytes.
 * @property parsedBytes Source bytes submitted by the selected parse path; excludes other scanning and cloning work.
 * @property blockCount Number of top-level blocks in the parsed snapshot.
 * @property reusedAstBlockCount Stable syntax blocks reused from the previous parse baseline.
 * @property reusedRenderObjectBlockCount Stable layout blocks cloned from the previous RenderNode baseline.
 * @property parseDurationMillis Parse-stage duration including associated snapshot work, in milliseconds.
 * @property layoutDurationMillis Layout/build stage duration used by streaming scheduling, in milliseconds.
 * @property totalDurationMillis Total build duration in milliseconds, including playback-index preparation; excludes playback ticks and drawing.
 * @property fallbackReason Diagnostic reason for full-parse fallback; empty when no reason was recorded.
 * @property renderObjectReuseEnabled Whether this session allows RenderNode reuse; other cache layers remain independent.
 * @property reuseCheckDurationMillis Time spent checking stable layout blocks for reuse, in milliseconds.
 * @property cloneDurationMillis Time spent cloning reusable layout blocks, in milliseconds.
 * @property renderObjectBuildDurationMillis Time spent creating the new layout tree, in milliseconds.
 * @property measureLayoutDurationMillis Combined measurement and placement time, in milliseconds.
 * @property publicationDurationMillis Time spent preparing the render document publication, in milliseconds.
 * @property layoutSetupDurationMillis Time spent preparing layout environments, in milliseconds.
 * @property measureDurationMillis Time spent measuring the layout tree, in milliseconds.
 * @property placementDurationMillis Time spent placing the measured nodes, in milliseconds.
 * @property nodeIdentityDurationMillis Time spent assigning layout-node identities, in milliseconds.
 * @property fragmentProjectionDurationMillis Time spent projecting layout into render fragments, in milliseconds.
 * @property interactionIndexDurationMillis Time spent building interaction indexes, in milliseconds.
 * @property parserDurationMillis Time spent inside the Markdown parser, in milliseconds.
 * @property astCloneDurationMillis Time spent cloning syntax-tree data, in milliseconds.
 * @property snapshotDurationMillis Time spent capturing parse snapshot metadata, in milliseconds.
 * @property prepareDurationMillis Time spent preparing this streaming build, in milliseconds.
 * @property baselineCommitDurationMillis Time spent committing reuse baselines after publication, in milliseconds.
 * @property buildMetrics Detailed counters: Nanoseconds keys measure time, Count keys measure work.
 */
data class MarklineStreamProfile(
    val parseMode: MarklineStreamParseMode, val inputBytes: Long, val parsedBytes: Long, val blockCount: Long,
    val reusedAstBlockCount: Long, val reusedRenderObjectBlockCount: Long,
    val parseDurationMillis: Double, val layoutDurationMillis: Double, val totalDurationMillis: Double, val fallbackReason: String,
    val renderObjectReuseEnabled: Boolean = true, val reuseCheckDurationMillis: Double = 0.0, val cloneDurationMillis: Double = 0.0,
    val renderObjectBuildDurationMillis: Double = 0.0, val measureLayoutDurationMillis: Double = 0.0, val publicationDurationMillis: Double = 0.0,
    val layoutSetupDurationMillis: Double = 0.0, val measureDurationMillis: Double = 0.0, val placementDurationMillis: Double = 0.0,
    val nodeIdentityDurationMillis: Double = 0.0, val fragmentProjectionDurationMillis: Double = 0.0, val interactionIndexDurationMillis: Double = 0.0,
    val parserDurationMillis: Double = 0.0, val astCloneDurationMillis: Double = 0.0, val snapshotDurationMillis: Double = 0.0,
    val prepareDurationMillis: Double = 0.0, val baselineCommitDurationMillis: Double = 0.0,
    /** Nanoseconds suffix denotes duration; Count suffix denotes work units. */
    val buildMetrics: Map<String, Long> = emptyMap()
)

/**
 * Result for one input revision. The receiver closes a delivered document unless a view accepts ownership.
 * @property revision Input revision associated with this update.
 * @property status Outcome of publication or default-action resolution.
 * @property final Whether input is complete; playback may still be active.
 * @property document Published document, or null for stale, rejected or failed updates; receiver owns it on delivery.
 * @property profile Optional recorded build costs and reuse counters.
 */
data class MarklineStreamUpdate(val revision: Long, val status: MarklineStreamRenderStatus, val final: Boolean, val document: MarklineDocument?, val profile: MarklineStreamProfile? = null) {
    /** True only when status is PUBLISHED and a document accompanies this update. */
    val published: Boolean get() = status == MarklineStreamRenderStatus.PUBLISHED && document != null
}

/**
 * Coalesces revisions on a serial worker and delivers callbacks on the main thread.
 * A published document belongs to the receiver and must be closed when no longer used.
 * PlaybackBuffered is the default. Connect MarklinePlaybackView.buildDemandHandler to setBuildDemand.
 * Without consumer feedback, construction remains enabled.
 * @param preparesPlayback Prepare the playback index before UI callbacks. Enable for MarklinePlaybackView; defaults to false for ordinary streams.
 * @param baseParam Content-independent configuration captured for subsequent builds.
 * @property renderObjectReuseEnabled Enables stable RenderNode cloning; other caches remain independent.
 */
@Keep
class MarklineStream @JvmOverloads constructor(
    baseParam: MarklineParam,
    val renderObjectReuseEnabled: Boolean = true,
    val schedulingPolicy: MarklineStreamSchedulingPolicy = MarklineStreamSchedulingPolicy.PLAYBACK_BUFFERED,
    val preparesPlayback: Boolean = false
) : Closeable {
    private val baseParam: MarklineParam
    private val customViewGenerator: CustomElementProviderManager
    private val executor = MarklineLatestOnlyExecutor("markline-stream-render")
    private val mainHandler = Handler(Looper.getMainLooper())
    private var nativePtr: Long
    private var closed = false
    private data class Pending(val revision: Long, val completion: ((MarklineStreamUpdate) -> Unit)?)
    private var pending: Pending? = null
    private var draining = false

    init {
        MarklineEngine.requireInitialized()
        val layoutStyle = baseParam.layoutStyle ?: MarklineConfig.snapshot()
        this.baseParam = baseParam.withLayoutStyle(layoutStyle)
        customViewGenerator = CustomElementProviderManager(this.baseParam.customElements, this.baseParam.foregroundColor, this.baseParam.backgroundColor)
        nativePtr = nCreate(this.baseParam, customViewGenerator.nPtr, renderObjectReuseEnabled, schedulingPolicy.ordinal, preparesPlayback)
    }

    /** Appends text; returns the queued revision, or zero if the request is rejected. */
    @Synchronized fun appendChunk(chunk: String, completion: ((MarklineStreamUpdate) -> Unit)? = null): Long = request(completion) { nAppend(nativePtr, chunk) }

    /** Replaces source content and invalidates work for its previous value. */
    @Synchronized fun replaceContent(content: String, completion: ((MarklineStreamUpdate) -> Unit)? = null): Long = request(completion) { nReplace(nativePtr, content) }

    /** Queues the final revision and closes input; a new stream is needed to restart. */
    @Synchronized fun finish(completion: ((MarklineStreamUpdate) -> Unit)? = null): Long = request(completion) { nFinish(nativePtr) }

    private fun request(completion: ((MarklineStreamUpdate) -> Unit)?, operation: () -> Long): Long {
        val status = when {
            closed -> MarklineStreamRenderStatus.CLOSED
            nativePtr == 0L -> MarklineStreamRenderStatus.INVALID_REQUEST
            nClosed(nativePtr) -> MarklineStreamRenderStatus.CLOSED
            else -> null
        }
        if (status != null) {
            deliver(MarklineStreamUpdate(currentRevision(), status, false, null), completion)
            return 0L
        }
        val revision = operation()
        return schedule(revision, completion)
    }

    @Synchronized private fun schedule(revision: Long, completion: ((MarklineStreamUpdate) -> Unit)?): Long {
        if (closed) {
            deliver(MarklineStreamUpdate(currentRevision(), MarklineStreamRenderStatus.CLOSED, false, null), completion)
            return 0L
        }
        if (revision == 0L) {
            val status = if (nativePtr != 0L && nClosed(nativePtr)) MarklineStreamRenderStatus.CLOSED else MarklineStreamRenderStatus.INVALID_REQUEST
            deliver(MarklineStreamUpdate(currentRevision(), status, false, null), completion)
            return 0L
        }
        if (schedulingPolicy != MarklineStreamSchedulingPolicy.ADAPTIVE) {
            pending?.let { deliver(MarklineStreamUpdate(it.revision, MarklineStreamRenderStatus.STALE, false, null), it.completion) }
            pending = Pending(revision, completion)
            executor.signalChange()
            kickDrain()
            return revision
        }
        val handle = nativePtr
        executor.execute(object : MarklineDroppableTask {
            override fun onDropped() {
                deliver(MarklineStreamUpdate(revision, MarklineStreamRenderStatus.STALE, false, null), completion)
            }

            override fun run() {
                executor.checkWorkerThread()
                if (!nClosed(handle)) {
                    try {
                        Thread.sleep(nRecommendedCoalescingDelayMilliseconds(handle).toLong())
                    } catch (_: InterruptedException) {
                        onDropped()
                        return
                    }
                }
                if (revision != nRevision(handle)) {
                    onDropped()
                    return
                }
                renderRevision(handle, revision, completion)
            }
        })
        return revision
    }


    private fun renderRevision(handle: Long, revision: Long, completion: ((MarklineStreamUpdate) -> Unit)?) {
        val buildStartedAt = System.nanoTime()
        val values = nRender(handle, revision)
        val status = MarklineStreamRenderStatus.values().getOrElse(values.getOrElse(0) { 4L }.toInt()) { MarklineStreamRenderStatus.INVALID_REQUEST }
        val resultRevision = values.getOrElse(1) { revision }
        val final = values.getOrElse(2) { 0L } != 0L
        val documentHandle = values.getOrElse(3) { 0L }
        val profile = if (values.getOrElse(4) { 0L } != 0L) {
            MarklineStreamProfileBridge.decode(values, nFallbackReason(handle, resultRevision),
                if (BuildConfig.DEBUG) nBuildMetrics(handle, resultRevision) ?: emptyMap() else emptyMap())
        } else null
        val current = nIsPublishedRevision(handle, resultRevision)
        val document = if (status == MarklineStreamRenderStatus.PUBLISHED && documentHandle != 0L && current) {
            val param = baseParam.withContent(nDocumentContent(documentHandle))
            MarklineDocument(documentHandle, param).also {
                it.streamBuildStartedAtNanos = buildStartedAt
                param.presentationSourceEnd = it.presentationSourceEnd()
                it.captureCustomViews()
            }
        } else {
            if (documentHandle != 0L) MarklineDocument(documentHandle, baseParam).close()
            null
        }
        val effectiveStatus = if (status == MarklineStreamRenderStatus.PUBLISHED && !current) MarklineStreamRenderStatus.STALE else status
        deliver(MarklineStreamUpdate(resultRevision, effectiveStatus, final, document, profile), completion)
    }

    // Called while holding this stream's monitor; demand-blocked drains release their worker.
    private fun kickDrain() {
        if (draining || pending == null || closed) return
        draining = true
        executor.execute(object : MarklineDroppableTask {
            override fun onDropped() { synchronized(this@MarklineStream) { draining = false; dropPending() } }
            override fun run() { drainPending() }
        })
    }

    private fun dropPending() {
        pending?.let { deliver(MarklineStreamUpdate(it.revision, MarklineStreamRenderStatus.STALE, false, null), it.completion) }
        pending = null
    }

    private fun drainPending() {
        executor.checkWorkerThread()
        while (true) {
            val generation = executor.wakeGeneration()
            var delay = 0
            var handle = 0L
            val work = synchronized(this) {
                if (closed || pending == null) { draining = false; return }
                handle = nativePtr
                delay = nNextBuildDelay(handle)
                if (delay == -1) { draining = false; return }
                if (delay <= 0) pending.also { pending = null } else null
            }
            if (work != null) renderRevision(handle, work.revision, work.completion)
            else try { executor.awaitChange(generation, delay.toLong()) }
            catch (_: InterruptedException) {
                synchronized(this) { draining = false; dropPending() }
                return
            }
        }
    }

    /** Consumer feedback for PLAYBACK_BUFFERED. First, replacement and final builds bypass demand.
     * Close on owner teardown to complete callbacks retained while demand is blocked. */
    @Synchronized fun setBuildDemand(needed: Boolean) {
        if (closed || nativePtr == 0L) return
        nSetBuildDemand(nativePtr, needed)
        executor.signalChange()
        if (needed) kickDrain()
    }

    private fun deliver(update: MarklineStreamUpdate, completion: ((MarklineStreamUpdate) -> Unit)?) {
        if (completion == null) {
            update.document?.close()
            return
        }
        mainHandler.post {
            val current = synchronized(this) { nativePtr != 0L && nIsPublishedRevision(nativePtr, update.revision) }
            if (current || update.status != MarklineStreamRenderStatus.PUBLISHED) completion(update)
            else {
                update.document?.close()
                completion(update.copy(status = MarklineStreamRenderStatus.STALE, document = null, profile = if (BuildConfig.DEBUG) update.profile else null))
            }
        }
    }

    private fun currentRevision(): Long = if (nativePtr == 0L) 0L else nRevision(nativePtr)

    /** Latest input revision, or zero after close; distinct from layout document generation. */
    val revision: Long @Synchronized get() = currentRevision()

    /** Accumulated Markdown source, including any suffix held back from display; empty after close. */
    val content: String @Synchronized get() = if (nativePtr == 0L) "" else nContent(nativePtr)

    /** Whether finish, cancel or close has stopped further input. */
    val isClosed: Boolean @Synchronized get() = closed || nativePtr == 0L || nClosed(nativePtr)

    /** Closes input and invalidates pending work without synchronously interrupting an in-flight build. */
    @Synchronized fun cancel() {
        if (nativePtr != 0L) nCancel(nativePtr)
        dropPending()
        executor.signalChange()
    }

    /** Releases this stream's handles. Already delivered documents remain caller-owned. */
    @Synchronized override fun close() {
        if (closed) return
        closed = true
        cancel()
        executor.shutdownNow()
        if (nativePtr != 0L) nFinalize(nativePtr)
        nativePtr = 0L
        customViewGenerator.close()
    }

    private external fun nCreate(param: MarklineParam, generatorPtr: Long, renderObjectReuseEnabled: Boolean, policy: Int, preparesPlayback: Boolean): Long

    private external fun nAppend(ptr: Long, chunk: String): Long

    private external fun nReplace(ptr: Long, content: String): Long

    private external fun nFinish(ptr: Long): Long

    private external fun nRender(ptr: Long, revision: Long): LongArray

    private external fun nFallbackReason(ptr: Long, revision: Long): String

    private external fun nBuildMetrics(ptr: Long, revision: Long): Map<String, Long>?

    private external fun nRevision(ptr: Long): Long

    private external fun nIsPublishedRevision(ptr: Long, revision: Long): Boolean

    private external fun nContent(ptr: Long): String

    private external fun nDocumentContent(documentPtr: Long): String

    private external fun nClosed(ptr: Long): Boolean

    private external fun nRecommendedCoalescingDelayMilliseconds(ptr: Long): Int

    private external fun nNextBuildDelay(ptr: Long): Int

    private external fun nSetBuildDemand(ptr: Long, needed: Boolean)

    private external fun nCancel(ptr: Long)

    private external fun nFinalize(ptr: Long)
}
