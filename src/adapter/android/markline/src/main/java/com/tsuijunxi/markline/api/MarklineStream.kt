//
//  MarklineStream.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.os.Handler
import android.os.Looper
import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.plugin.CustomViewGeneratorManager
import com.tsuijunxi.markline.native_.plugin.ICustomViewGenerator
import java.io.Closeable

/** Result status: PUBLISHED carries a document; other statuses report why no document was delivered. */
enum class MarklineStreamRenderStatus { PUBLISHED, STALE, BUILD_FAILED, CLOSED, INVALID_REQUEST }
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
 * @property totalDurationMillis Total recorded build duration, in milliseconds; excludes screen drawing and playback.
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
 * @param baseParam Content-independent configuration captured for subsequent builds.
 * @property renderObjectReuseEnabled Enables stable RenderNode cloning; other caches remain independent.
 */
@Keep
class MarklineStream @JvmOverloads constructor(baseParam: MarklineParam, val renderObjectReuseEnabled: Boolean = true) : Closeable {
    private val baseParam: MarklineParam
    private val customViewGenerator: CustomViewGeneratorManager
    private val executor = MarklineLatestOnlyExecutor("markline-stream-render")
    private val mainHandler = Handler(Looper.getMainLooper())
    private var nativePtr: Long
    private var closed = false
    private var requestsStarted = false
    private val layoutStyle: MarklineStyle

    init {
        MarklineEngine.requireInitialized()
        layoutStyle = baseParam.layoutStyle ?: MarklineConfig.snapshot()
        this.baseParam = baseParam.withLayoutStyle(layoutStyle)
        customViewGenerator = CustomViewGeneratorManager(this.baseParam.customViews)
        nativePtr = nCreate(this.baseParam, customViewGenerator.nPtr, renderObjectReuseEnabled)
    }

    /** Legacy wrapper API; register before input starts. Prefer baseParam.customViews to retain callbacks across rebuilds. */
    @Synchronized fun registerViewGenerator(name: String, generator: ICustomViewGenerator) {
        check(!closed && nativePtr != 0L && !nClosed(nativePtr)) { "MarklineStream is closed" }
        check(!requestsStarted) { "View generators must be registered before the first stream request" }
        customViewGenerator.registerViewGenerator(name, generator)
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
        if (revision != 0L) requestsStarted = true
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
                customViewGenerator.beginBuild()
                val values = nRender(handle, revision)
                val status = MarklineStreamRenderStatus.values().getOrElse(values.getOrElse(0) { 4L }.toInt()) { MarklineStreamRenderStatus.INVALID_REQUEST }
                val resultRevision = values.getOrElse(1) { revision }
                val final = values.getOrElse(2) { 0L } != 0L
                val documentHandle = values.getOrElse(3) { 0L }
                val profile = if (values.getOrElse(4) { 0L } != 0L) {
                    MarklineStreamProfile(
                        parseMode = MarklineStreamParseMode.values().getOrElse(values.getOrElse(5) { 0L }.toInt()) { MarklineStreamParseMode.FULL },
                        inputBytes = values.getOrElse(6) { 0L },
                        parsedBytes = values.getOrElse(7) { 0L },
                        blockCount = values.getOrElse(8) { 0L },
                        reusedAstBlockCount = values.getOrElse(9) { 0L },
                        reusedRenderObjectBlockCount = values.getOrElse(10) { 0L },
                        parseDurationMillis = values.getOrElse(11) { 0L }.toDouble() / 1_000_000.0,
                        layoutDurationMillis = values.getOrElse(12) { 0L }.toDouble() / 1_000_000.0,
                        totalDurationMillis = values.getOrElse(13) { 0L }.toDouble() / 1_000_000.0,
                        fallbackReason = nFallbackReason(handle, resultRevision),
                        renderObjectReuseEnabled = values.getOrElse(14) { 1L } != 0L,
                        reuseCheckDurationMillis = values.getOrElse(15) { 0L }.toDouble() / 1_000_000.0,
                        cloneDurationMillis = values.getOrElse(16) { 0L }.toDouble() / 1_000_000.0,
                        renderObjectBuildDurationMillis = values.getOrElse(17) { 0L }.toDouble() / 1_000_000.0,
                        measureLayoutDurationMillis = values.getOrElse(18) { 0L }.toDouble() / 1_000_000.0,
                        publicationDurationMillis = values.getOrElse(19) { 0L }.toDouble() / 1_000_000.0,
                        layoutSetupDurationMillis = values.getOrElse(20) { 0L }.toDouble() / 1_000_000.0,
                        measureDurationMillis = values.getOrElse(21) { 0L }.toDouble() / 1_000_000.0,
                        placementDurationMillis = values.getOrElse(22) { 0L }.toDouble() / 1_000_000.0,
                        nodeIdentityDurationMillis = values.getOrElse(23) { 0L }.toDouble() / 1_000_000.0,
                        fragmentProjectionDurationMillis = values.getOrElse(24) { 0L }.toDouble() / 1_000_000.0,
                        interactionIndexDurationMillis = values.getOrElse(25) { 0L }.toDouble() / 1_000_000.0,
                        parserDurationMillis = values.getOrElse(26) { 0L }.toDouble() / 1_000_000.0,
                        astCloneDurationMillis = values.getOrElse(27) { 0L }.toDouble() / 1_000_000.0,
                        snapshotDurationMillis = values.getOrElse(28) { 0L }.toDouble() / 1_000_000.0,
                        prepareDurationMillis = values.getOrElse(29) { 0L }.toDouble() / 1_000_000.0,
                        baselineCommitDurationMillis = values.getOrElse(30) { 0L }.toDouble() / 1_000_000.0,
                        buildMetrics = nBuildMetrics(handle, resultRevision)
                    )
                } else null
                val current = nIsPublishedRevision(handle, resultRevision)
                val document = if (status == MarklineStreamRenderStatus.PUBLISHED && documentHandle != 0L && current) {
                    val param = baseParam.withContent(nDocumentContent(documentHandle)).withLayoutStyle(layoutStyle)
                    MarklineDocument(documentHandle, param).also {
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
        })
        return revision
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
                completion(update.copy(status = MarklineStreamRenderStatus.STALE, document = null, profile = null))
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

    private external fun nCreate(param: MarklineParam, generatorPtr: Long, renderObjectReuseEnabled: Boolean): Long

    private external fun nAppend(ptr: Long, chunk: String): Long

    private external fun nReplace(ptr: Long, content: String): Long

    private external fun nFinish(ptr: Long): Long

    private external fun nRender(ptr: Long, revision: Long): LongArray

    private external fun nFallbackReason(ptr: Long, revision: Long): String

    private external fun nBuildMetrics(ptr: Long, revision: Long): Map<String, Long>

    private external fun nRevision(ptr: Long): Long

    private external fun nIsPublishedRevision(ptr: Long, revision: Long): Boolean

    private external fun nContent(ptr: Long): String

    private external fun nDocumentContent(documentPtr: Long): String

    private external fun nClosed(ptr: Long): Boolean

    private external fun nRecommendedCoalescingDelayMilliseconds(ptr: Long): Int

    private external fun nCancel(ptr: Long)

    private external fun nFinalize(ptr: Long)
}
