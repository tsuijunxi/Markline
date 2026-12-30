//
//  MarklineDocument.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.BuildConfig
import com.tsuijunxi.markline.native_.diagnostics.SamplePaintDiagnostics

import com.tsuijunxi.markline.native_.plugin.DeferredCustomElementView
import com.tsuijunxi.markline.native_.runtime.MarklinePlaybackFrame
import com.tsuijunxi.markline.native_.runtime.BlockPaintLayer

import androidx.annotation.Keep
import android.graphics.RectF
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.utils.IView
import com.tsuijunxi.markline.native_.utils.Logger
import com.tsuijunxi.markline.native_.plugin.CustomImageView
import java.io.Closeable
import java.util.*
import kotlin.collections.HashMap

/**
 * One visual selection region in document logical coordinates.
 * @property x Horizontal origin in document logical units (dp).
 * @property y Vertical origin in document logical units (dp).
 * @property width Width in logical units (dp).
 * @property height Height in logical units (dp).
 * @property sourceStart Inclusive UTF-8 source byte offset; -1 when unavailable.
 * @property sourceEnd Exclusive UTF-8 source byte offset; -1 when unavailable.
 * @property blockContainerIdentifier Owning overflow host identifier; empty or null for main-document content.
 */
@Keep
data class MarklineSelectionRect(
    val x: Float,
    val y: Float,
    val width: Float,
    val height: Float,
    val sourceStart: Int = -1,
    val sourceEnd: Int = -1,
    val blockContainerIdentifier: String = ""
)

/**
 * Published geometry and code metadata for a native overflow host.
 * @property index Index used to select this host's subplan in the current publication.
 * @property identifier Lookup identifier within the associated document publication.
 * @property kind Container or action kind.
 * @property x Horizontal origin in document logical units (dp).
 * @property y Vertical origin in document logical units (dp).
 * @property viewportWidth Visible host width in logical units.
 * @property viewportHeight Visible host height in logical units.
 * @property contentWidth Full scrollable content width in logical units.
 * @property contentHeight Full scrollable content height in logical units.
 * @property offsetX Initial horizontal scroll offset in logical units.
 * @property offsetY Initial vertical scroll offset in logical units.
 * @property horizontallyScrollable Whether content extends beyond the horizontal viewport.
 * @property verticallyScrollable Whether content extends beyond the vertical viewport.
 * @property pinnedLeadingWidth Width of the fixed line-number region in logical units.
 * @property headerHeight Measured code header height in logical units.
 * @property showsCodeLanguage Whether the code header includes its language label.
 * @property showsCodeCopyButton Whether the code header includes a whole-block copy action.
 * @property codeLanguage Code fence language label, or empty when unspecified.
 * @property codeText Parsed code body without fences or line numbers; parser normalization may change tabs/newlines.
 */
@Keep
data class MarklineBlockContainerSpec(
    val index: Int,
    val identifier: String,
    val kind: MarklineBlockContainerKind,
    val x: Float,
    val y: Float,
    val viewportWidth: Float,
    val viewportHeight: Float,
    val contentWidth: Float,
    val contentHeight: Float,
    val offsetX: Float,
    val offsetY: Float,
    val horizontallyScrollable: Boolean,
    val verticallyScrollable: Boolean,
    val pinnedLeadingWidth: Float = 0f,
    val headerHeight: Float = 0f,
    val showsCodeLanguage: Boolean = false,
    val showsCodeCopyButton: Boolean = false,
    val codeLanguage: String = "",
    val codeText: String = ""
)

/**
 * A semantic accessibility node from one publication; positions use document logical units.
 * @property nodeId Accessibility node identifier within this publication.
 * @property targetIdentifier Core semantic target used for activation.
 * @property hostId Host-supplied identity used to associate accessibility elements.
 * @property stableId Optional host identity stable across compatible updates.
 * @property blockContainerIdentifier Owning overflow host identifier; empty or null for main-document content.
 * @property parentId Parent accessibility node identifier.
 * @property snapshotRevision Publication identity of the accessibility snapshot.
 * @property role Semantic role used by event or accessibility handling.
 * @property x Horizontal origin in document logical units (dp).
 * @property y Vertical origin in document logical units (dp).
 * @property width Width in logical units (dp).
 * @property height Height in logical units (dp).
 * @property sourceStart Inclusive UTF-8 source byte offset; -1 when unavailable.
 * @property sourceEnd Exclusive UTF-8 source byte offset; -1 when unavailable.
 * @property interactive Whether this node exposes an interaction target.
 * @property url Link or image address, when applicable.
 * @property label Visible or alternative text, when available.
 * @property children Child node identifiers in reading order.
 * @property actions Actions exposed to assistive technology.
 * @property headingLevel Heading level, or zero for non-heading nodes.
 * @property checked Whether a task node is checked.
 * @property imageResourceUrls Image resources represented by this node, independent of its activation URL.
 */
@Keep
data class MarklineAccessibilityNode @JvmOverloads constructor(
    val nodeId: Int,
    val targetIdentifier: Int,
    val hostId: Long = 0L,
    val stableId: String? = null,
    val blockContainerIdentifier: String? = null,
    val parentId: Int,
    val snapshotRevision: Long,
    val role: MarklineAccessibilityRole,
    val x: Float,
    val y: Float,
    val width: Float,
    val height: Float,
    val sourceStart: Int,
    val sourceEnd: Int,
    val interactive: Boolean,
    val url: String?,
    val label: String?,
    val children: List<Int>,
    val actions: List<MarklineAccessibilityAction>,
    val headingLevel: Int = 0,
    val checked: Boolean = false,
    val imageResourceUrls: List<String> = emptyList()
)

/**
 * Visible heading anchor and geometry from a single document publication.
 * @property identifier Lookup identifier within the associated document publication.
 * @property title Visible heading text, without Markdown delimiters.
 * @property level Heading level from 1 through 6.
 * @property x Horizontal origin in document logical units (dp).
 * @property y Vertical origin in document logical units (dp).
 * @property width Width in logical units (dp).
 * @property height Height in logical units (dp).
 * @property sourceStart Inclusive UTF-8 source byte offset; -1 when unavailable.
 * @property sourceEnd Exclusive UTF-8 source byte offset; -1 when unavailable.
 */
@Keep
data class MarklineHeading(
    val identifier: String,
    val title: String,
    val level: Int,
    val x: Float,
    val y: Float,
    val width: Float,
    val height: Float,
    val sourceStart: Int,
    val sourceEnd: Int
)

/**
 * Read-only preview computed from the complete laid-out document.
 * @property text Visible preview text.
 * @property contentHeight Preview body height in logical units, excluding the expand/collapse control.
 * @property lineCount Number of included visual layout bands, not source newline count.
 * @property truncated Whether additional laid-out content lies beyond this preview.
 */
@Keep
data class MarklineSummary(val text: String, val contentHeight: Float, val lineCount: Int, val truncated: Boolean)

/**
 * Owns a native publication until close(). Native access is serialized against close().
 * Source offsets use UTF-8 bytes, not Kotlin String indices; geometry uses document units.
 * Obtain documents from MarklineEngine or a stream, not by inventing handles.
 * @property param Captured build configuration used for subsequent width/style rebuilds.
 */
@Keep
class MarklineDocument internal constructor(@Volatile private var nativePtr: Long, val param: MarklineParam) : Closeable {
    init {
        Logger.d("MarklineDocument") { "MarklineDocument build called!" }
    }

    // Monotonic worker start for playback scheduling, retained with a publication.
    internal var streamBuildStartedAtNanos = 0L
    private val customViewList = LinkedList<IView>()
    // The publication owns its views even when no factories ran for this revision.
    @Synchronized internal fun captureCustomViews() {
        setCustomViewList(if (nativePtr != 0L) nGetCustomViews(nativePtr).orEmpty() else emptyList())
    }

    /** Replaces retained attachment wrappers; use during setup, not concurrently with mounting or close. */
    private fun setCustomViewList(list: List<IView>) {
        customViewList.clear()
        customViewList.addAll(list)
    }

    /** Attachment mounting data for platform hosts; not a public content API. */
    internal val attachmentViews: List<IView> get() = customViewList

    /** Whether this publication retains native attachments, including image wrappers. */
    fun hasCustomViews(): Boolean = customViewList.isNotEmpty()

    internal fun hasHostDefinedCustomViews(): Boolean = customViewList.any { it !is CustomImageView }

    /** Heading geometry is in document logical units; source offsets are UTF-8 bytes. */
    @Synchronized fun getHeadings(): List<MarklineHeading> {
        if (nativePtr == 0L) return emptyList()
        return nGetHeadings(nativePtr)?.map { map ->
            MarklineHeading((map["identifier"] as? String).orEmpty(), (map["title"] as? String).orEmpty(),
                (map["level"] as? Int) ?: 0, (map["x"] as? Float) ?: 0f, (map["y"] as? Float) ?: 0f,
                (map["width"] as? Float) ?: 0f, (map["height"] as? Float) ?: 0f,
                (map["sourceStart"] as? Int) ?: -1, (map["sourceEnd"] as? Int) ?: -1)
        }.orEmpty()
    }

    /** Literal rendered-text search without changing selection; results use cluster geometry. */
    @JvmOverloads @Synchronized fun findText(query: String, caseSensitive: Boolean = true, limit: Int = 1000): List<MarklineSelectionSnapshot> =
        if (nativePtr == 0L || limit <= 0) emptyList() else nFindText(nativePtr, query, caseSensitive, limit.coerceAtMost(10000)).orEmpty()

    /** Computes a preview without changing publication; zero disables truncation. */
    @Synchronized fun getSummary(lineLimit: Int): MarklineSummary {
        val map = if (nativePtr != 0L) nGetSummary(nativePtr, lineLimit.coerceAtLeast(0)) else null
        return MarklineSummary((map?.get("text") as? String).orEmpty(), (map?.get("contentHeight") as? Float) ?: 0f,
            (map?.get("lineCount") as? Int) ?: 0, (map?.get("truncated") as? Boolean) ?: false)
    }

    /** Optional worker-thread index preparation; does not parse or relayout. */
    @Synchronized fun preparePlayback(): Boolean = nativePtr != 0L && nPreparePlayback(nativePtr)

    @Synchronized internal fun isSourceAppendOf(previous: MarklineDocument): Boolean =
        nativePtr != 0L && nSourceExtends(nativePtr, previous.nativePtr)

    @Synchronized internal fun sourceContent(): String = if (nativePtr != 0L) nGetSourceContent(nativePtr).orEmpty() else ""

    @Synchronized internal fun presentationSourceEnd(): Long = if (nativePtr != 0L) nGetPresentationSourceEnd(nativePtr) else -1L

    @Synchronized internal fun advancePlaybackProgress(progress: Double, budget: Double, scrollOverrides: DoubleArray?, remainingBudget: DoubleArray? = null): Double {
        require(remainingBudget == null || remainingBudget.size == 1)
        remainingBudget?.set(0, 0.0)
        if (nativePtr != 0L) return nAdvancePlaybackProgress(nativePtr, progress, budget, scrollOverrides, remainingBudget)
        return 0.0
    }

    @Synchronized internal fun discardPlaybackCaches() {
        if (nativePtr != 0L) nDiscardPlaybackCaches(nativePtr)
    }

    @Synchronized internal fun playbackFrame(progress: Double, resumeSource: Int = -1, includeText: Boolean = true, visualSourceStart: Int = Int.MAX_VALUE): MarklinePlaybackFrame {
        val map = if (nativePtr != 0L) nGetPlaybackFrame(nativePtr, progress, resumeSource, includeText, visualSourceStart) else null
        val visualUnits = (map?.get("visualUnits") as? DoubleArray) ?: doubleArrayOf()
        return MarklinePlaybackFrame((map?.get("progress") as? Double) ?: 0.0, (map?.get("total") as? Double) ?: 0.0,
            (map?.get("height") as? Float) ?: 0f, (map?.get("sourceEnd") as? Int) ?: 0,
            (map?.get("complete") as? Boolean) ?: true, (map?.get("text") as? String).orEmpty(),
            (map?.get("clips") as? DoubleArray) ?: doubleArrayOf(), (map?.get("rowTop") as? Float) ?: 0f, (map?.get("nextProgress") as? Double) ?: Double.POSITIVE_INFINITY,
            (map?.get("activeBlockContainerId") as? String).orEmpty(), (map?.get("chromeClips") as? DoubleArray) ?: doubleArrayOf(),
            (map?.get("hasTrailingCaret") as? Boolean) ?: false,
            (map?.get("trailingCaret") as? DoubleArray) ?: doubleArrayOf(),
            (map?.get("trailingBlockContainerId") as? String).orEmpty(), visualUnits,
            List(visualUnits.size / 8) { (map?.get("visualBlock$it") as? String).orEmpty() })
    }

    @Synchronized internal fun foregroundRight(index: Int): Float =
        if (nativePtr != 0L) nForegroundRight(nativePtr, index) else 0f

    @Synchronized internal fun gutterPages(previous: MarklineDocument, index: Int): IntArray? =
        if (nativePtr == 0L || previous.nativePtr == 0L || param.foregroundColor != previous.param.foregroundColor ||
            param.backgroundColor != previous.param.backgroundColor) null
        else nGutterPages(nativePtr, previous.nativePtr, index)

    @Synchronized internal fun paintGutterPage(index: Int, graphics: Graphics2D, start: Int, count: Int): Boolean =
        nativePtr != 0L && nPaintGutterPage(nativePtr, index, graphics, android.os.Build.VERSION.SDK_INT,
            param.foregroundColor, start, count)

    @Synchronized internal fun canReuseBlockPaint(previous: MarklineDocument, index: Int, pinned: Boolean): Boolean =
        nativePtr != 0L && previous.nativePtr != 0L &&
            param.foregroundColor == previous.param.foregroundColor && param.backgroundColor == previous.param.backgroundColor &&
            nCanReuseBlockPaint(nativePtr, previous.nativePtr, index, pinned)

    @Synchronized internal fun paintDamageFrom(previous: MarklineDocument?): RectF? {
        if (nativePtr == 0L || previous == null || previous.nativePtr == 0L ||
            param.foregroundColor != previous.param.foregroundColor || param.backgroundColor != previous.param.backgroundColor) return null
        val values = nGetPaintDamage(nativePtr, previous.nativePtr) ?: return null
        return RectF(values[0], values[1], values[0] + values[2], values[1] + values[3])
    }

    @Synchronized internal fun usesResource(resourceId: String): Boolean =
        nativePtr != 0L && resourceId.isNotEmpty() && nUsesResource(nativePtr, resourceId)

    /** Includes code and table hosts; their rectangles are in document coordinates. */
    @Synchronized fun getBlockContainers(): List<MarklineBlockContainerSpec> {
        if (nativePtr == 0L) return emptyList()
        return nGetBlockContainers(nativePtr)?.map { map ->
            MarklineBlockContainerSpec(
                index = (map["index"] as? Int) ?: -1,
                identifier = (map["identifier"] as? String).orEmpty(),
                kind = MarklineBlockContainerKind.fromNative(map["kind"] as Int),
                x = (map["x"] as? Float) ?: 0f,
                y = (map["y"] as? Float) ?: 0f,
                viewportWidth = (map["viewportWidth"] as? Float) ?: 0f,
                viewportHeight = (map["viewportHeight"] as? Float) ?: 0f,
                contentWidth = (map["contentWidth"] as? Float) ?: 0f,
                contentHeight = (map["contentHeight"] as? Float) ?: 0f,
                offsetX = (map["offsetX"] as? Float) ?: 0f,
                offsetY = (map["offsetY"] as? Float) ?: 0f,
                horizontallyScrollable = (map["horizontallyScrollable"] as? Boolean) ?: false,
                verticallyScrollable = (map["verticallyScrollable"] as? Boolean) ?: false,
                pinnedLeadingWidth = (map["pinnedLeadingWidth"] as? Float) ?: 0f,
                headerHeight = (map["headerHeight"] as? Float) ?: 0f,
                showsCodeLanguage = (map["showsCodeLanguage"] as? Boolean) ?: false,
                showsCodeCopyButton = (map["showsCodeCopyButton"] as? Boolean) ?: false,
                codeLanguage = (map["codeLanguage"] as? String).orEmpty(),
                codeText = (map["codeText"] as? String).orEmpty()
            )
        } ?: emptyList()
    }

    /** Returns code hosts from this publication; codeText excludes fences and UI line numbers. */
    fun getCodeBlocks(): List<MarklineBlockContainerSpec> = getBlockContainers().filter { it.kind == MarklineBlockContainerKind.CODE_BLOCK }

    /** Full layout width in logical document units, rounded by the native bridge; zero after close. */
    @Synchronized fun getWidth(): Int {
        if (nativePtr == 0L) return 0
        return nGetWidth(nativePtr)
    }

    /** Full layout height in logical document units; excludes preview controls and playback clipping. */
    @Synchronized fun getHeight(): Int {
        if (nativePtr == 0L) return 0
        return nGetHeight(nativePtr)
    }

    /** Paints the complete plan at the supplied logical origin. Use a compatible canvas on its owning thread. */
    @Synchronized internal fun paintFullPlan(g2: Graphics2D, x: Int, y: Int): Boolean {
        if (nativePtr == 0L) return false
        return if (BuildConfig.DEBUG) SamplePaintDiagnostics.paint(g2.getRootView(), true) { nPaintDocument(nativePtr, g2, x, y, android.os.Build.VERSION.SDK_INT, param.foregroundColor) }
        else nPaintDocument(nativePtr, g2, x, y, android.os.Build.VERSION.SDK_INT, param.foregroundColor)
    }

    /** Paints the main plan, excluding commands delegated to native overflow hosts. */
    @Synchronized internal fun paintMain(g2: Graphics2D, x: Int, y: Int): Boolean {
        if (nativePtr == 0L) return false
        return if (BuildConfig.DEBUG) SamplePaintDiagnostics.paint(g2.getRootView(), true) { nPaintMain(nativePtr, g2, x, y, android.os.Build.VERSION.SDK_INT, param.foregroundColor) }
        else nPaintMain(nativePtr, g2, x, y, android.os.Build.VERSION.SDK_INT, param.foregroundColor)
    }

    /** Paints the indexed overflow plan, or its fixed line-number layer when pinned is true; false on failure. */
    @JvmOverloads @Synchronized internal fun paintBlockContainer(index: Int, g2: Graphics2D, pinned: Boolean = false, layer: BlockPaintLayer = BlockPaintLayer.Complete): Boolean {
        if (nativePtr == 0L || index < 0) return false
        return if (BuildConfig.DEBUG) SamplePaintDiagnostics.paint(g2.getRootView(), false) { nPaintBlockContainer(nativePtr, index, g2, android.os.Build.VERSION.SDK_INT, param.foregroundColor, pinned, layer.nativeValue) }
        else nPaintBlockContainer(nativePtr, index, g2, android.os.Build.VERSION.SDK_INT, param.foregroundColor, pinned, layer.nativeValue)
    }

    /** Returns visible rendered text, not Markdown source; streaming may exclude the waiting suffix. */
    @Synchronized fun getRawContent(): String? {
        if (nativePtr == 0L) return ""
        return nGetRawContent(nativePtr)
    }

    /** Returns this publication's layout identity; zero after close. Independent of stream revision. */
    @Synchronized fun getDocumentGeneration(): Long = if (nativePtr == 0L) 0L else nGetDocumentGeneration(nativePtr)

    /** Resolves a hit in document coordinates without executing the default action. */
    @Synchronized fun createActivateEvent(x: Float, y: Float, origin: MarklineEventOrigin = MarklineEventOrigin.TOUCH): MarklineActivateEvent? {
        if (nativePtr == 0L) return null
        return nCreateActivateEvent(nativePtr, x, y, origin.nativeValue)
    }

    /** Resolves a current semantic target without executing its default action; null if unavailable. */
    @Synchronized fun createActivateEventForTarget(targetIdentifier: Int, origin: MarklineEventOrigin = MarklineEventOrigin.PROGRAMMATIC): MarklineActivateEvent? {
        if (nativePtr == 0L) return null
        return nCreateActivateEventForTarget(nativePtr, targetIdentifier, origin.nativeValue)
    }

    /** Creates a selection covering the published visible text; null when no valid event can be produced. */
    @Synchronized fun createSelectAllEvent(): MarklineSelectionEvent? = if (nativePtr == 0L) null else nCreateSelectAllEvent(nativePtr)

    /** Resolves anchor/focus in document logical coordinates; returns null after close or on failure. */
    @Synchronized fun createSelectionEvent(anchorX: Float, anchorY: Float, focusX: Float, focusY: Float, phase: MarklineSelectionPhase, origin: MarklineEventOrigin = MarklineEventOrigin.TOUCH): MarklineSelectionEvent? {
        if (nativePtr == 0L) return null
        return nCreateSelectionEvent(nativePtr, anchorX, anchorY, focusX, focusY, phase.nativeValue, origin.nativeValue)
    }

    /** Rejects events from stale generations; the caller executes any allowed action. */
    @Synchronized fun completeActivateEvent(event: MarklineActivateEvent, disposition: MarklineEventDisposition): MarklineDefaultActionDecision? {
        if (nativePtr == 0L) return null
        return nCompleteActivateEvent(nativePtr, event, disposition.nativeValue)
    }

    /** Queries hit metadata at a document-local logical point; null for no result or a closed document. */
    @Synchronized internal fun getAreaInfo(x: Float, y: Float): HashMap<String, Any>? {
        if (nativePtr == 0L) return null
        return nGetAreaInfo(nativePtr, x, y)?.apply {
            (get("role") as? Int)?.let { put("role", MarklineEventTargetRole.fromNative(it)) }
            (get("defaultActionStatus") as? Int)?.let { put("defaultActionStatus", MarklineDefaultActionStatus.fromNative(it)) }
        }
    }

    /** Associates a host identity with a current-generation accessibility node; ignores stale generations. */
    @Synchronized internal fun setDocumentAccessibilityIdentity(generation: Long, nodeId: Int, hostId: Long, stableId: String?) {
        if (nativePtr == 0L) return
        nSetAccessibilityDocumentIdentity(nativePtr, generation, nodeId, hostId, stableId)
    }

    /** Replaces host identities for the supplied generation; false if the publication no longer matches. */
    @Synchronized internal fun replaceDocumentAccessibilityIdentities(generation: Long, nodes: List<MarklineAccessibilityNode>): Boolean {
        if (nativePtr == 0L || generation == 0L) return false
        val valid = nodes.filter { it.nodeId >= 0 && it.hostId != 0L && !it.stableId.isNullOrEmpty() }
        return nReplaceAccessibilityDocumentIdentities(
            nativePtr,
            generation,
            valid.map { it.nodeId }.toIntArray(),
            valid.map { it.hostId }.toLongArray(),
            valid.mapNotNull { it.stableId }.toTypedArray()
        )
    }

    /** Clears host identities only for the supplied publication generation. */
    @Synchronized internal fun clearDocumentAccessibilityIdentities(generation: Long) {
        if (nativePtr == 0L) return
        nClearAccessibilityDocumentIdentities(nativePtr, generation)
    }

    /** Returns semantic nodes and document-local logical geometry; empty after close. */
    @Synchronized fun getAccessibilityNodes(): List<MarklineAccessibilityNode> {
        if (nativePtr == 0L) return emptyList()
        return nGetAccessibilityNodes(nativePtr)?.map { map ->
            MarklineAccessibilityNode(
                nodeId = (map["nodeId"] as? Int) ?: -1,
                targetIdentifier = (map["targetIdentifier"] as? Int) ?: -1,
                hostId = (map["hostId"] as? Long) ?: 0L,
                stableId = map["stableId"] as? String,
                blockContainerIdentifier = map["blockContainerIdentifier"] as? String,
                parentId = (map["parentId"] as? Int) ?: -1,
                snapshotRevision = (map["snapshotRevision"] as? Long) ?: 0L,
                role = MarklineAccessibilityRole.fromNative(map["role"] as Int),
                x = (map["x"] as? Float) ?: 0f,
                y = (map["y"] as? Float) ?: 0f,
                width = (map["width"] as? Float) ?: 0f,
                height = (map["height"] as? Float) ?: 0f,
                sourceStart = (map["sourceStart"] as? Int) ?: -1,
                sourceEnd = (map["sourceEnd"] as? Int) ?: -1,
                interactive = (map["interactive"] as? Boolean) ?: false,
                url = map["url"] as? String,
                label = map["label"] as? String,
                children = (map["children"] as? IntArray)?.toList() ?: emptyList(),
                actions = (map["actions"] as? IntArray)?.map { MarklineAccessibilityAction.fromNative(it) } ?: emptyList(),
                headingLevel = (map["headingLevel"] as? Int) ?: 0,
                checked = (map["checked"] as? Boolean) ?: false,
                imageResourceUrls = (map["imageResourceUrls"] as? Array<*>)?.filterIsInstance<String>().orEmpty()
            )
        } ?: emptyList()
    }

    /**
     * Returns an independently closeable reference to this native publication, without
     * reparsing or relayout. Use it when another view must own the same prepared content.
     * Throws if this reference is closed or the native registry cannot retain it.
     */
    @Synchronized fun retain(): MarklineDocument {
        check(nativePtr != 0L) { "Cannot retain a closed document" }
        val handle = nRetain(nativePtr)
        check(handle != 0L) { "Cannot retain an unavailable document" }
        val retained = MarklineDocument(handle, param)
        retained.streamBuildStartedAtNanos = streamBuildStartedAtNanos
        return try {
            // Attachment wrappers already belong to this publication; retaining it
            // needs no JNI tree walk or another factory invocation.
            retained.setCustomViewList(customViewList)
            retained
        } catch (error: Throwable) {
            retained.close()
            throw error
        }
    }

    /** Idempotent; native queries after release return their empty or absent result. */
    @Synchronized override fun close() {
        Logger.d("MarklineDocument") { "MarklineDocument close called!" }
        if (nativePtr != 0L) {
            nFinalize(nativePtr)
            nativePtr = 0
        }
    }


    companion object {
        private external fun nRetain(ptr: Long): Long

        private external fun nFinalize(ptr: Long)

        private external fun nPaintDocument(ptr: Long, g2: Graphics2D, x: Int, y: Int, apiLevel: Int, foregroundColor: Int): Boolean

        private external fun nPaintMain(ptr: Long, g2: Graphics2D, x: Int, y: Int, apiLevel: Int, foregroundColor: Int): Boolean

        private external fun nPaintBlockContainer(ptr: Long, index: Int, g2: Graphics2D, apiLevel: Int, foregroundColor: Int, pinned: Boolean, layer: Int): Boolean

        private external fun nGetWidth(ptr: Long): Int

        private external fun nGetHeight(ptr: Long): Int

        private external fun nGetRawContent(ptr: Long): String?

        private external fun nGetCustomViews(ptr: Long): List<IView>?

        private external fun nGetDocumentGeneration(ptr: Long): Long

        private external fun nForegroundRight(ptr: Long, index: Int): Float
        private external fun nGutterPages(ptr: Long, previousPtr: Long, index: Int): IntArray?
        private external fun nPaintGutterPage(ptr: Long, index: Int, graphics: Graphics2D, apiLevel: Int,
                                             foregroundColor: Int, start: Int, count: Int): Boolean
        private external fun nCanReuseBlockPaint(ptr: Long, previousPtr: Long, index: Int, pinned: Boolean): Boolean

        private external fun nGetPaintDamage(ptr: Long, previousPtr: Long): FloatArray?

        private external fun nUsesResource(ptr: Long, resourceId: String): Boolean

        private external fun nCreateActivateEvent(ptr: Long, x: Float, y: Float, origin: Int): MarklineActivateEvent?

        private external fun nCreateActivateEventForTarget(ptr: Long, targetIdentifier: Int, origin: Int): MarklineActivateEvent?

        private external fun nCreateSelectionEvent(ptr: Long, anchorX: Float, anchorY: Float, focusX: Float, focusY: Float, phase: Int, origin: Int): MarklineSelectionEvent?

        private external fun nCreateSelectAllEvent(ptr: Long): MarklineSelectionEvent?

        private external fun nCompleteActivateEvent(ptr: Long, event: MarklineActivateEvent, disposition: Int): MarklineDefaultActionDecision?

        private external fun nGetAreaInfo(ptr: Long, x: Float, y: Float) : HashMap<String, Any>?

        private external fun nGetBlockContainers(ptr: Long): ArrayList<HashMap<String, Any>>?

        private external fun nGetAccessibilityNodes(ptr: Long): ArrayList<HashMap<String, Any>>?

        private external fun nGetHeadings(ptr: Long): ArrayList<HashMap<String, Any>>?

        private external fun nFindText(ptr: Long, query: String, caseSensitive: Boolean, limit: Int): ArrayList<MarklineSelectionSnapshot>?

        private external fun nGetSummary(ptr: Long, lineLimit: Int): HashMap<String, Any>?

        private external fun nSourceExtends(ptr: Long, previous: Long): Boolean
        private external fun nAdvancePlaybackProgress(ptr: Long, progress: Double, budget: Double, scrollOverrides: DoubleArray?, remainingBudget: DoubleArray?): Double

        private external fun nGetPlaybackFrame(ptr: Long, progress: Double, resumeSource: Int, includeText: Boolean, visualSourceStart: Int): HashMap<String, Any>?

        private external fun nDiscardPlaybackCaches(ptr: Long)

        private external fun nPreparePlayback(ptr: Long): Boolean

        private external fun nGetSourceContent(ptr: Long): String?

        private external fun nGetPresentationSourceEnd(ptr: Long): Long

        private external fun nReplaceAccessibilityDocumentIdentities(ptr: Long, generation: Long, nodeIds: IntArray, hostIds: LongArray, stableIds: Array<String>): Boolean

        private external fun nSetAccessibilityDocumentIdentity(ptr: Long, generation: Long, nodeId: Int, hostId: Long, stableId: String?)

        private external fun nClearAccessibilityDocumentIdentities(ptr: Long, generation: Long)

    }
}
