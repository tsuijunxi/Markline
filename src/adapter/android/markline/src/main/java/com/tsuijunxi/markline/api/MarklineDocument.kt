package com.tsuijunxi.markline.api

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
 * @Author: tsuijunxi
 * @Date:   2023/04/06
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
    val checked: Boolean = false
)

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

@Keep
data class MarklineSummary(val text: String, val contentHeight: Float, val lineCount: Int, val truncated: Boolean)

internal data class MarklinePlaybackFrame(val progress: Double = 0.0, val total: Double = 0.0,
    val height: Float = 0f, val sourceEnd: Int = 0, val complete: Boolean = true,
    val text: String = "", val clips: DoubleArray = doubleArrayOf(), val rowTop: Float = 0f)

/**
 * Owns a native publication until close(). Native access is serialized against close().
 * Source offsets use UTF-8 bytes, not Kotlin String indices; geometry uses document units.
 */
@Keep
class MarklineDocument(@Volatile private var nativePtr: Long, val param: MarklineParam) : Closeable {
    init {
        Logger.d("MarklineDocument", "MarklineDocument build called!")
    }

    private val customViewList = LinkedList<IView>()
    // The publication owns its views even when no factories ran for this revision.
    @Synchronized internal fun captureCustomViews() {
        setCustomViewList(if (nativePtr != 0L) nGetCustomViews(nativePtr).orEmpty() else emptyList())
    }

    fun setCustomViewList(list: List<IView>) {
        customViewList.clear()
        customViewList.addAll(list)
    }

    fun getCustomViewList(): List<IView> {
        return customViewList
    }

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

    @Synchronized internal fun sourceContent(): String = if (nativePtr != 0L) nGetSourceContent(nativePtr).orEmpty() else ""

    @Synchronized internal fun presentationSourceEnd(): Long = if (nativePtr != 0L) nGetPresentationSourceEnd(nativePtr) else -1L

    @Synchronized internal fun playbackFrame(progress: Double, resumeSource: Int = -1): MarklinePlaybackFrame {
        val map = if (nativePtr != 0L) nGetPlaybackFrame(nativePtr, progress, resumeSource) else null
        return MarklinePlaybackFrame((map?.get("progress") as? Double) ?: 0.0, (map?.get("total") as? Double) ?: 0.0,
            (map?.get("height") as? Float) ?: 0f, (map?.get("sourceEnd") as? Int) ?: 0,
            (map?.get("complete") as? Boolean) ?: true, (map?.get("text") as? String).orEmpty(),
            (map?.get("clips") as? DoubleArray) ?: doubleArrayOf(), (map?.get("rowTop") as? Float) ?: 0f)
    }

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

    fun getCodeBlocks(): List<MarklineBlockContainerSpec> = getBlockContainers().filter { it.kind == MarklineBlockContainerKind.CODE_BLOCK }

    @Synchronized fun getWidth(): Int {
        if (nativePtr == 0L) return 0
        return nGetWidth(nativePtr)
    }

    @Synchronized fun getHeight(): Int {
        if (nativePtr == 0L) return 0
        return nGetHeight(nativePtr)
    }

    @Synchronized fun paintDocument(g2: Graphics2D, x: Int, y: Int): Boolean {
        if (nativePtr == 0L) return false
        return nPaintDocument(nativePtr, g2, x, y, android.os.Build.VERSION.SDK_INT, param.foregroundColor)
    }

    @Synchronized fun paintMain(g2: Graphics2D, x: Int, y: Int): Boolean {
        if (nativePtr == 0L) return false
        return nPaintMain(nativePtr, g2, x, y, android.os.Build.VERSION.SDK_INT, param.foregroundColor)
    }

    @JvmOverloads @Synchronized fun paintBlockContainer(index: Int, g2: Graphics2D, pinned: Boolean = false): Boolean {
        if (nativePtr == 0L || index < 0) return false
        return nPaintBlockContainer(nativePtr, index, g2, android.os.Build.VERSION.SDK_INT, param.foregroundColor, pinned)
    }

    @Synchronized fun getRawContent(): String? {
        if (nativePtr == 0L) return ""
        return nGetRawContent(nativePtr)
    }

    @Synchronized fun getDocumentGeneration(): Long = if (nativePtr == 0L) 0L else nGetDocumentGeneration(nativePtr)

    /** Resolves a hit in document coordinates without executing the default action. */
    @Synchronized fun createActivateEvent(x: Float, y: Float, origin: MarklineEventOrigin = MarklineEventOrigin.TOUCH): MarklineActivateEvent? {
        if (nativePtr == 0L) return null
        return nCreateActivateEvent(nativePtr, x, y, origin.nativeValue)
    }

    @Synchronized fun createActivateEventForTarget(targetIdentifier: Int, origin: MarklineEventOrigin = MarklineEventOrigin.PROGRAMMATIC): MarklineActivateEvent? {
        if (nativePtr == 0L) return null
        return nCreateActivateEventForTarget(nativePtr, targetIdentifier, origin.nativeValue)
    }

    @Synchronized fun createSelectAllEvent(): MarklineSelectionEvent? = if (nativePtr == 0L) null else nCreateSelectAllEvent(nativePtr)

    @Synchronized fun createSelectionEvent(anchorX: Float, anchorY: Float, focusX: Float, focusY: Float, phase: MarklineSelectionPhase, origin: MarklineEventOrigin = MarklineEventOrigin.TOUCH): MarklineSelectionEvent? {
        if (nativePtr == 0L) return null
        return nCreateSelectionEvent(nativePtr, anchorX, anchorY, focusX, focusY, phase.nativeValue, origin.nativeValue)
    }

    /** Rejects events from stale generations; the caller executes any allowed action. */
    @Synchronized fun completeActivateEvent(event: MarklineActivateEvent, disposition: MarklineEventDisposition): MarklineDefaultActionDecision? {
        if (nativePtr == 0L) return null
        return nCompleteActivateEvent(nativePtr, event, disposition.nativeValue)
    }

    @Synchronized fun getAreaInfo(x: Float, y: Float): HashMap<String, Any>? {
        if (nativePtr == 0L) return null
        return nGetAreaInfo(nativePtr, x, y)?.apply {
            (get("role") as? Int)?.let { put("role", MarklineEventTargetRole.fromNative(it)) }
            (get("defaultActionStatus") as? Int)?.let { put("defaultActionStatus", MarklineDefaultActionStatus.fromNative(it)) }
        }
    }

    @Synchronized fun setDocumentAccessibilityIdentity(generation: Long, nodeId: Int, hostId: Long, stableId: String?) {
        if (nativePtr == 0L) return
        nSetAccessibilityDocumentIdentity(nativePtr, generation, nodeId, hostId, stableId)
    }

    @Synchronized fun replaceDocumentAccessibilityIdentities(generation: Long, nodes: List<MarklineAccessibilityNode>): Boolean {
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

    @Synchronized fun clearDocumentAccessibilityIdentities(generation: Long) {
        if (nativePtr == 0L) return
        nClearAccessibilityDocumentIdentities(nativePtr, generation)
    }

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
                checked = (map["checked"] as? Boolean) ?: false
            )
        } ?: emptyList()
    }

    /** Idempotent; native queries after release return their empty or absent result. */
    @Synchronized override fun close() {
        Logger.d("MarklineDocument", "MarklineDocument close called!")
        if (nativePtr != 0L) {
            nFinalize(nativePtr)
            nativePtr = 0
        }
    }


    companion object {
        private external fun nFinalize(ptr: Long)

        private external fun nPaintDocument(ptr: Long, g2: Graphics2D, x: Int, y: Int, apiLevel: Int, foregroundColor: Int): Boolean

        private external fun nPaintMain(ptr: Long, g2: Graphics2D, x: Int, y: Int, apiLevel: Int, foregroundColor: Int): Boolean

        private external fun nPaintBlockContainer(ptr: Long, index: Int, g2: Graphics2D, apiLevel: Int, foregroundColor: Int, pinned: Boolean): Boolean

        private external fun nGetWidth(ptr: Long): Int

        private external fun nGetHeight(ptr: Long): Int

        private external fun nGetRawContent(ptr: Long): String?

        private external fun nGetCustomViews(ptr: Long): List<IView>?

        private external fun nGetDocumentGeneration(ptr: Long): Long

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

        private external fun nGetPlaybackFrame(ptr: Long, progress: Double, resumeSource: Int): HashMap<String, Any>?

        private external fun nPreparePlayback(ptr: Long): Boolean

        private external fun nGetSourceContent(ptr: Long): String?

        private external fun nGetPresentationSourceEnd(ptr: Long): Long

        private external fun nReplaceAccessibilityDocumentIdentities(ptr: Long, generation: Long, nodeIds: IntArray, hostIds: LongArray, stableIds: Array<String>): Boolean

        private external fun nSetAccessibilityDocumentIdentity(ptr: Long, generation: Long, nodeId: Int, hostId: Long, stableId: String?)

        private external fun nClearAccessibilityDocumentIdentities(ptr: Long, generation: Long)

    }
}
