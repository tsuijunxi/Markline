//
//  MarklineView.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.runtime.MarklineDroppableTask
import com.tsuijunxi.markline.native_.runtime.MarklineLatestOnlyExecutor
import com.tsuijunxi.markline.native_.runtime.MarklineRelayoutAction
import com.tsuijunxi.markline.native_.runtime.MarklineRelayoutCoordinator
import com.tsuijunxi.markline.native_.runtime.MarklineRelayoutState
import com.tsuijunxi.markline.native_.runtime.MarklineRelayoutTelemetry
import com.tsuijunxi.markline.native_.view.BlockContainerView
import com.tsuijunxi.markline.native_.view.MarklineAccessibilityHelper
import com.tsuijunxi.markline.native_.view.MarklineSelectionHandle
import com.tsuijunxi.markline.native_.view.MarklineSelectionOverlay

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.PointF
import android.graphics.RectF
import android.graphics.Rect
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.net.Uri
import android.util.AttributeSet
import android.util.TypedValue
import android.view.ActionMode
import android.view.GestureDetector
import android.view.Menu
import android.view.MenuItem
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import androidx.core.view.ViewCompat
import android.widget.FrameLayout
import android.widget.ScrollView
import android.widget.Button
import android.text.TextUtils
import androidx.core.widget.NestedScrollView
import com.tsuijunxi.markline.native_.utils.RetryImageLayout
import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.utils.screenDensity
import kotlin.math.abs
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt
import java.util.WeakHashMap

@Keep
data class MarklineAccessibilityPublicationReceipt(val generation: Long, val nodeCount: Int, val accepted: Boolean, val current: Boolean)

/**
 * Custom selection-menu item.
 * @property identifier Callback key; must be nonempty and must not use the reserved markline. prefix.
 * @property title Nonempty user-visible menu title.
 */
@Keep
data class MarklineSelectionAction(val identifier: String, val title: String) {
    init { require(identifier.isNotEmpty() && title.isNotEmpty() && !identifier.startsWith("markline.")) }
}

/** Main-thread event callbacks; the host executes permitted default actions. */
interface MarklineViewListener {
    /** Receives a main-thread event before default-action resolution; return the desired disposition. */
    fun onEvent(view: MarklineView, event: MarklineEvent): MarklineEventDisposition = MarklineEventDisposition.CONTINUE
    /** Receives the resolved decision; the host performs permitted navigation/image/task actions. */
    fun onDefaultAction(view: MarklineView, event: MarklineEvent, decision: MarklineDefaultActionDecision) {}
    /** Handles a host accessibility action on main; return true when handled. */
    fun didPerformAccessibilityAction(view: MarklineView, action: MarklineAccessibilityAction, node: MarklineAccessibilityNode, info: Map<String, Any>): Boolean = false
}

/** Host rebuild hooks, required to recreate host-defined native attachments. Complete each request once. */
interface MarklineRelayoutHandler {
    /** Rebuilds at a logical dp width, recreating custom generators; complete once with a document or null. */
    fun rebuild(document: MarklineDocument, logicalWidth: Double, completion: (MarklineDocument?) -> Unit)

    /** Override for appearance updates; the width-only overload cannot apply typography or colors. */
    fun rebuild(document: MarklineDocument, param: MarklineParam, completion: (MarklineDocument?) -> Unit) { completion(null) }
}

private enum class MarklineSelectionGestureMode { NONE, EXTEND, HANDLE }

/** Native document host. Configure, bind and interact with it on the main thread. */
@Keep
class MarklineView @JvmOverloads constructor(context: Context, attrs: AttributeSet? = null, defStyleAttr: Int = 0) : FrameLayout(context, attrs, defStyleAttr) {
    /** Additional selection-menu items; built-in actions remain available. */
    var selectionActions: List<MarklineSelectionAction> = emptyList()
        set(value) { field = value.toList(); selectionActionMode?.invalidate() }
    /** Main-thread callback for a custom menu item, with its identifier and selected visible text. */
    var selectionActionHandler: ((identifier: String, selectedText: String) -> Unit)? = null
    /** Current visible selection text, or an empty string when no selection is active. */
    val selectedText: String get() = selectionOverlay.selectedText
    private var listener: MarklineViewListener? = null
    private var document: MarklineDocument? = null
    private var internallyOwnedDocument: MarklineDocument? = null
    private val g2 = Graphics2D(context)
    private val bgPaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val relayoutCoordinator = MarklineRelayoutCoordinator()
    private var relayoutExecutor = MarklineLatestOnlyExecutor("markline-relayout")
    private var relayoutHandler: MarklineRelayoutHandler? = null
    private val mainHandler = Handler(Looper.getMainLooper())
    private var pendingAppearance: MarklineParam? = null
    internal var playbackGeometryDidChangeHandler: (() -> Unit)? = null
    private val blockContainers = linkedMapOf<String, BlockContainerView>()
    private val blockContainerOffsets = mutableMapOf<String, Int>()
    private val nativeAccessibilityFlags = WeakHashMap<View, Int>()
    private val retryAccessibilityIds = WeakHashMap<RetryImageLayout, Int>()
    private var nextRetryAccessibilityId = -2000000
    private var interactionGeneration = 0L
    private var touchStartGeneration: Long? = null
    private val selectionOverlay = MarklineSelectionOverlay(context, ::projectSelectionRect)
    private var summaryInfo = MarklineSummary("", 0f, 0, false)
    private var calculatedSummaryLimit = -1
    private var summaryButton: Button? = null
    private var summarySavedClipping = true
    /** Preview visual-band limit; zero disables truncation. Attachments are kept whole. */
    var summaryLineLimit: Int = 0
        set(value) {
            check(Looper.myLooper() == Looper.getMainLooper())
            val limit = value.coerceAtLeast(0)
            if (field == limit) return
            if (field == 0 && limit > 0) summarySavedClipping = clipChildren
            field = limit
            clipChildren = if (limit > 0) true else summarySavedClipping
            summaryPresentationChanged()
        }
    /** User expansion preference, retained when adopting a replacement document. */
    var summaryExpanded: Boolean = false
        set(value) {
            check(Looper.myLooper() == Looper.getMainLooper())
            if (field == value) return
            field = value
            if (summaryLineLimit == 0) return
            summaryPresentationChanged()
        }
    /** Whether the current content exceeds the preview limit and is currently collapsed. */
    val isSummaryCollapsed: Boolean get() = summaryLineLimit > 0 && summaryInfo.truncated && !summaryExpanded
    private val summaryContentHeight: Float get() = if (isSummaryCollapsed) summaryInfo.contentHeight else (document?.getHeight() ?: 0).toFloat()
    /** Effective height in logical dp, including the expand/collapse control when present. */
    val displayHeight: Float get() = summaryContentHeight + if (summaryLineLimit > 0 && summaryInfo.truncated) 44f else 0f
    /** Main-thread notification of effective expansion and display height in logical units. */
    var summaryChangeHandler: ((Boolean, Float) -> Unit)? = null
    /** Search matches accepted for the current document; use applySearchResults to replace them. */
    var searchMatches: List<MarklineSelectionSnapshot> = emptyList()
        private set
    /** Emphasized match index, or -1 for none; does not change text selection or scroll position. */
    var activeSearchResultIndex: Int = -1
        set(value) {
            check(Looper.myLooper() == Looper.getMainLooper())
            field = if (value in searchMatches.indices) value else -1
            invalidate()
        }
    private val searchPaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private var selectionGestureMode = MarklineSelectionGestureMode.NONE
    private var selectionAnchor = PointF()
    private var selectionFocus = PointF()
    private var selectionStartGeneration = 0L
    private var lockedSelectionHost: BlockContainerView? = null
    private var selectionActionMode: ActionMode? = null
    private var suppressActionModeCancellation = false
    private var autoScrollPixelsPerFrame = 0
    private var autoScrollVerticalPixelsPerFrame = 0
    private var verticalAutoScrollHost: View? = null
    private var autoScrollViewPoint = PointF()
    private val imageSizeListener: (String) -> Unit = { resourceId ->
        val current = document
        if (current != null && current.usesResource(resourceId)) {
            val logicalWidth = if (width > 0) width.toDouble() / screenDensity.toDouble() else current.param.logicalMaxWidth()
            requestRelayout(logicalWidth, true)
        }
    }
    private val selectionGestureDetector = GestureDetector(context, object : GestureDetector.SimpleOnGestureListener() {
        override fun onDown(event: MotionEvent): Boolean = true
        override fun onLongPress(event: MotionEvent) { beginSelectionAtViewPoint(event.x, event.y) }
    })
    private val selectionAutoScroll = object : Runnable {
        override fun run() {
            val host = lockedSelectionHost
            if (selectionGestureMode == MarklineSelectionGestureMode.NONE || selectionStartGeneration != interactionGeneration) { stopSelectionAutoScroll(); return }
            val before = IntArray(2)
            getLocationInWindow(before)
            val previousX = host?.scrollView?.scrollX ?: 0
            host?.scrollView?.scrollBy(autoScrollPixelsPerFrame, 0)
            verticalAutoScrollHost?.scrollBy(0, autoScrollVerticalPixelsPerFrame)
            val after = IntArray(2)
            getLocationInWindow(after)
            autoScrollViewPoint.offset((before[0] - after[0]).toFloat(), (before[1] - after[1]).toFloat())
            if ((host?.scrollView?.scrollX ?: 0) == previousX && before.contentEquals(after)) {
                stopSelectionAutoScroll(); return
            }
            if (dispatchSelection(MarklineSelectionPhase.CHANGE, documentPointForViewPoint(autoScrollViewPoint.x, autoScrollViewPoint.y))) {
                updateSelectionAutoScroll(autoScrollViewPoint.x, autoScrollViewPoint.y)
            }
        }
    }
    private val accessibilityHelper = MarklineAccessibilityHelper(
        this,
        { projectedAccessibilityNodes() },
        { node, action, sequence -> performAccessibilityAction(node, action, sequence) },
        { interactionGeneration }
    )

    init {
        setOnHierarchyChangeListener(object : ViewGroup.OnHierarchyChangeListener {
            override fun onChildViewAdded(parent: View?, child: View?) {
                if (child == null) return
                nativeAccessibilityFlags[child] = child.importantForAccessibility
                child.importantForAccessibility = IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS
            }
            override fun onChildViewRemoved(parent: View?, child: View?) {
                if (child != null) nativeAccessibilityFlags.remove(child)?.let { child.importantForAccessibility = it }
            }
        })
        setWillNotDraw(false)
        clipChildren = false
        g2.setRootView(this)
        g2.setTextLayoutWidthFromRootView(true)
        ViewCompat.setAccessibilityDelegate(this, accessibilityHelper)
        importantForAccessibility = IMPORTANT_FOR_ACCESSIBILITY_YES
    }

    /** Installs or removes the main-thread event listener. */
    fun setListener(listener : MarklineViewListener?) {
        this.listener = listener
    }

    /** Installs a host rebuild hook for width/style changes involving custom attachments. */
    fun setRelayoutHandler(handler: MarklineRelayoutHandler?) {
        relayoutHandler = handler
    }

    /** Returns relayout scheduling/adoption counters for diagnostics. */
    internal fun getRelayoutTelemetry(): MarklineRelayoutTelemetry = relayoutCoordinator.snapshot()
    internal var willRebuildHandler: (() -> Unit)? = null
    internal var documentBoundHandler: ((MarklineDocument) -> Unit)? = null

    // (container index, logical scroll offset) pairs. Null is the common
    // unscrolled path; do not allocate/copy every container's viewport per tick.
    internal fun playbackScrollOverrides(): DoubleArray? {
        var offsets: DoubleArray? = null
        var count = 0
        for (host in blockContainers.values) {
            val offset = host.scrollView.scrollX / screenDensity
            if (offset == host.spec.offsetX) continue
            val values = offsets ?: DoubleArray(blockContainers.size * 2).also { offsets = it }
            values[count++] = host.spec.index.toDouble()
            values[count++] = offset.toDouble()
        }
        return offsets?.let { if (count == it.size) it else it.copyOf(count) }
    }

    internal fun applyPlaybackTextFade(fade: com.tsuijunxi.markline.native_.runtime.PlaybackTextFade) {
        val ranges = fade.opacity()
        val had = g2.playbackTextOpacity != null
        g2.playbackTextOpacity = ranges
        if (had || ranges != null) { g2.invalidateTextRender(null); invalidate() }
        blockContainers.forEach { (identifier, host) -> host.applyTextOpacity(fade.opacity(identifier)) }
    }

    internal fun applyPlaybackFrame(frame: com.tsuijunxi.markline.native_.runtime.MarklinePlaybackFrame?) {
        blockContainers.values.forEach { it.applyPlaybackFrame(frame) }
    }

    internal fun retainPlaybackViewport(enabled: Boolean) {
        g2.retainPlaybackViewport(enabled)
    }

    internal fun invalidatePlaybackRegion(top: Float, bottom: Float) {
        g2.invalidateTextRender(RectF(0f, top, width / screenDensity, bottom))
        invalidate(0, (top * screenDensity).toInt(), width, kotlin.math.ceil(bottom * screenDensity).toInt())
    }

    /** Internal child host; the containing SDK view retains and closes the document. */
    internal fun mountDocument(document: MarklineDocument) {
        mountDocument(document, false)
    }

    /**
     * Takes ownership on main; replacement or release closes the accepted document.
     * Returns false without taking ownership on a worker thread or for a closed document.
     * Do not close or transfer a document while this view owns it.
     */
    fun adoptDocument(document: MarklineDocument): Boolean {
        if (Looper.myLooper() != Looper.getMainLooper() || document.getWidth() <= 0) return false
        mountDocument(document, true)
        return true
    }

    // Playback installs the next clip (or clears it) synchronously after mounting.
    internal fun mountPlaybackDocument(document: MarklineDocument) = mountDocument(document, false, true)

    private fun mountDocument(document: MarklineDocument, takeOwnership: Boolean, playback: Boolean = false) {
        clearSearchHighlights()
        pendingAppearance = null
        if (relayoutExecutor.isShutdown()) {
            relayoutExecutor = MarklineLatestOnlyExecutor("markline-relayout")
        }
        g2.invalidateTextRender(document.paintDamageFrom(this.document))
        cancelSelection()
        val previousOwned = internallyOwnedDocument
        if (previousOwned !== document) previousOwned?.close()
        // Rebinding the same publication must not silently relinquish ownership.
        internallyOwnedDocument = if (takeOwnership || previousOwned === document) document else null
        interactionGeneration += 1
        touchStartGeneration = null
        blockContainers.forEach { (identifier, host) ->
            blockContainerOffsets[identifier] = host.scrollView.scrollX
        }
        val reusableHosts = document.getBlockContainers().mapNotNull { spec ->
            blockContainers[spec.identifier]?.takeIf { it.canRebind(spec, document) }
        }.toSet()
        // Keep retained native attachments and compatible block containers until paint reconciles them.
        for (index in childCount - 1 downTo 0) {
            val child = getChildAt(index)
            // Re-adding the overlay above retained images forces another z-order pass during paint.
            if (child === selectionOverlay) continue
            if (child is RetryImageLayout && document.usesResource(child.sourceUrl)) continue
            if (child in reusableHosts || g2.ownsMountedCustomView(child)) continue
            RetryImageLayout.cancelRequestsIn(child)
            removeViewInLayout(child)
        }
        blockContainers.entries.removeAll { it.value !in reusableHosts }
        this.document = document
        calculatedSummaryLimit = -1
        addBlockContainers(document, playback)
        if (selectionOverlay.parent == null) {
            addView(selectionOverlay, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        }
        selectionOverlay.bind(null)
        refreshSummary()
        documentBoundHandler?.invoke(document)
    }

    /**
     * Atomically replaces the current document with a published stream snapshot.
     * A successful call transfers ownership of the update's document to this view.
     */
    fun applyStreamUpdate(update: MarklineStreamUpdate): Boolean {
        if (Looper.myLooper() != Looper.getMainLooper() || !update.published) return false
        val nextDocument = update.document ?: return false
        return adoptDocument(nextDocument)
    }

    /**
     * Binds the document only after its complete document identity batch is accepted.
     * A stale generation leaves the current document and interaction generation untouched.
     */
    internal fun mountDocumentWithDocumentAccessibility(
        document: MarklineDocument,
        generation: Long,
        nodes: List<MarklineAccessibilityNode>,
        completion: ((MarklineAccessibilityPublicationReceipt) -> Unit)? = null
    ): Boolean {
        if (generation == 0L || !document.replaceDocumentAccessibilityIdentities(generation, nodes)) {
            completion?.invoke(MarklineAccessibilityPublicationReceipt(generation, 0, false, false))
            return false
        }
        mountDocument(document)
        val receipt = MarklineAccessibilityPublicationReceipt(generation, nodes.size, true, false)
        val posted = post {
            completion?.invoke(receipt.copy(current = this.document === document))
        }
        if (!posted) completion?.invoke(receipt)
        return true
    }

    private fun addBlockContainers(document: MarklineDocument, playback: Boolean) {
        document.getBlockContainers().forEach { spec ->
            if (spec.identifier.isEmpty() || spec.viewportWidth <= 0f || spec.viewportHeight <= 0f) {
                return@forEach
            }
            val host = blockContainers[spec.identifier]?.also { it.bind(document, spec, playback) } ?: BlockContainerView(context, document, spec, { x, y -> performTapAtDocumentPoint(x, y) }, {
                selectionOverlay.refreshProjection()
                playbackGeometryDidChangeHandler?.invoke()
                invalidate()
                accessibilityHelper.refresh()
            }, { identifier -> copyCodeBlock(identifier) })
            val width = kotlin.math.ceil(spec.viewportWidth * screenDensity).toInt()
            val height = kotlin.math.ceil(spec.viewportHeight * screenDensity).toInt()
            host.layoutParams = LayoutParams(width, height)
            host.x = spec.x * screenDensity
            host.y = spec.y * screenDensity
            if (host.parent !== this) addView(host)
            blockContainers[spec.identifier] = host
            blockContainerOffsets[spec.identifier]?.let { offset ->
                host.post { host.scrollView.scrollTo(offset, host.scrollView.scrollY) }
            }
        }
    }

    private fun measureHeight(): Int {
        return kotlin.math.ceil(displayHeight * screenDensity).toInt() + paddingTop + paddingBottom
    }

    private fun summaryPresentationChanged() {
        cancelSelection()
        clearSearchHighlights()
        interactionGeneration += 1
        touchStartGeneration = null
        refreshSummary()
    }

    private fun refreshSummary() {
        if (calculatedSummaryLimit != summaryLineLimit) {
            summaryInfo = if (summaryLineLimit > 0) document?.getSummary(summaryLineLimit) ?: MarklineSummary("", 0f, 0, false) else MarklineSummary("", 0f, 0, false)
            calculatedSummaryLimit = summaryLineLimit
        }
        val hasFooter = summaryLineLimit > 0 && summaryInfo.truncated
        if (hasFooter && summaryButton == null) {
            summaryButton = Button(context).apply {
                setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
                setSingleLine(true); ellipsize = TextUtils.TruncateAt.END
                minWidth = 0; minimumWidth = 0; minHeight = 0; minimumHeight = 0
                setPadding(0, 0, 0, 0)
                setOnClickListener { summaryExpanded = !summaryExpanded }
            }
        }
        summaryButton?.let { button ->
            button.text = if (isSummaryCollapsed) "Show more" else "Show less"
            button.visibility = if (hasFooter) VISIBLE else GONE
            val background = document?.param?.backgroundColor ?: Color.WHITE
            button.setBackgroundColor(if (Color.alpha(background) == 0) Color.WHITE else background)
            button.setTextColor(document?.param?.foregroundColor ?: Color.BLACK)
            if (hasFooter && button.parent !== this) addView(button, LayoutParams(LayoutParams.MATCH_PARENT, kotlin.math.ceil(44 * screenDensity).toInt()))
            button.bringToFront()
        }
        if (isSummaryCollapsed) blockContainers.forEach { (id, host) -> host.scrollView.scrollTo(0, 0); blockContainerOffsets[id] = 0 }
        requestLayout()
        invalidate()
        accessibilityHelper.refresh()
        summaryChangeHandler?.invoke(!isSummaryCollapsed, displayHeight)
        if (isSummaryCollapsed) requestRectangleOnScreen(Rect(0, 0, measureWidth(), kotlin.math.ceil(min(summaryContentHeight, 44f) * screenDensity).toInt()), true)
    }

    private fun summaryAccessibilityNode(id: Int, role: MarklineAccessibilityRole, text: String, y: Float, height: Float, actions: List<MarklineAccessibilityAction>): MarklineAccessibilityNode =
        MarklineAccessibilityNode(nodeId = id, targetIdentifier = -1, stableId = "summary/$id", parentId = -1,
            snapshotRevision = interactionGeneration, role = role, x = 0f, y = y, width = measureWidth() / screenDensity, height = height,
            sourceStart = -1, sourceEnd = -1, interactive = actions.isNotEmpty(), url = null, label = text, children = emptyList(), actions = actions)

    private fun projectedAccessibilityNodes(): List<MarklineAccessibilityNode> {
        val result = mutableListOf<MarklineAccessibilityNode>()
        if (isSummaryCollapsed) {
            result.add(summaryAccessibilityNode(-1000000, MarklineAccessibilityRole.TEXT, summaryInfo.text.ifEmpty { "Document preview" }, 0f, summaryContentHeight, emptyList()))
        }
        if (summaryLineLimit > 0 && summaryInfo.truncated) {
            result.add(summaryAccessibilityNode(-1000001, MarklineAccessibilityRole.BUTTON, if (isSummaryCollapsed) "Show more" else "Show less", summaryContentHeight, 44f, listOf(MarklineAccessibilityAction.TOGGLE_SUMMARY)))
        }
        if (isSummaryCollapsed) return result
        val footer = result.toList()
        result.clear()
        for (node in document?.getAccessibilityNodes().orEmpty()) {
            val host = node.blockContainerIdentifier?.let { blockContainers[it] }
            if (node.role == MarklineAccessibilityRole.CODE && host?.spec?.showsCodeCopyButton == true) {
                val spec = host.spec
                val width = min(56f, spec.viewportWidth)
                result.add(node.copy(nodeId = -2 - spec.index, targetIdentifier = -1, parentId = -1, role = MarklineAccessibilityRole.BUTTON,
                    stableId = "code.copy/${spec.identifier}", label = "Copy complete code", actions = listOf(MarklineAccessibilityAction.COPY_CODE), children = emptyList(),
                    x = spec.x + spec.viewportWidth - width, y = spec.y, width = width, height = spec.headerHeight, interactive = true, snapshotRevision = interactionGeneration))
            }
            var projected = node.copy(snapshotRevision = interactionGeneration)
            if (!node.blockContainerIdentifier.isNullOrEmpty()) {
                if (host == null) continue
                val offsetX = host.scrollView.scrollX / screenDensity
                val offsetY = host.scrollView.scrollY / screenDensity
                val left = max(node.x - offsetX, host.spec.x + host.spec.pinnedLeadingWidth)
                val top = max(node.y - offsetY, host.spec.y + host.spec.headerHeight)
                val right = min(node.x + node.width - offsetX, host.spec.x + host.spec.viewportWidth)
                val bottom = min(node.y + node.height - offsetY, host.spec.y + host.spec.viewportHeight)
                if (right <= left || bottom <= top) continue
                projected = projected.copy(x = left, y = top, width = right - left, height = bottom - top)
            }
            val retries = retryImagesForNode(projected).map { image ->
                val id = retryAccessibilityIds.getOrPut(image) { nextRetryAccessibilityId-- }
                val bounds = imageAccessibilityBounds(image)
                val left = max(bounds.left / screenDensity, projected.x)
                val top = max(bounds.top / screenDensity, projected.y)
                val right = min(bounds.right / screenDensity, projected.x + projected.width)
                val bottom = min(bounds.bottom / screenDensity, projected.y + projected.height)
                projected.copy(nodeId = id, targetIdentifier = -1, role = MarklineAccessibilityRole.BUTTON,
                    stableId = "image.retry/$id", label = "Retry image: ${image.altText.ifBlank { node.label.orEmpty() }}",
                    actions = listOf(MarklineAccessibilityAction.RETRY_IMAGE), children = emptyList(), interactive = true,
                    imageResourceUrls = listOf(image.sourceUrl), x = left, y = top, width = right - left, height = bottom - top)
            }
            if (node.role != MarklineAccessibilityRole.IMAGE || retries.isEmpty()) result.add(projected)
            result.addAll(retries)
        }
        result.addAll(footer)
        return result
    }

    private fun imageAccessibilityBounds(image: RetryImageLayout): Rect {
        val bounds = RectF(0f, 0f, image.width.toFloat(), image.height.toFloat())
        var child: View = image
        while (child !== this) {
            val parent = child.parent as? View ?: return Rect()
            child.matrix.mapRect(bounds)
            bounds.offset((child.left - parent.scrollX).toFloat(), (child.top - parent.scrollY).toFloat())
            child = parent
        }
        return Rect().also { bounds.roundOut(it) }
    }

    private fun retryImagesForNode(node: MarklineAccessibilityNode, group: ViewGroup = this): List<RetryImageLayout> {
        if (node.imageResourceUrls.isEmpty()) return emptyList()
        val matches = mutableListOf<RetryImageLayout>()
        val retryId = node.nodeId.takeIf { node.actions.contains(MarklineAccessibilityAction.RETRY_IMAGE) }
        val nodeBounds = Rect((node.x * screenDensity).toInt(), (node.y * screenDensity).toInt(),
            ((node.x + node.width) * screenDensity).toInt(), ((node.y + node.height) * screenDensity).toInt())
        for (index in group.childCount - 1 downTo 0) {
            val child = group.getChildAt(index)
            if (child is RetryImageLayout && child.sourceUrl in node.imageResourceUrls && child.loadState == RetryImageLayout.LoadState.Failed &&
                (retryId == null || retryAccessibilityIds[child] == retryId)) {
                if (Rect.intersects(imageAccessibilityBounds(child), nodeBounds)) matches.add(child)
            }
            if (child is ViewGroup) matches.addAll(retryImagesForNode(node, child))
        }
        return matches
    }

    private fun measureWidth(): Int {
        val logicalWidth = document?.param?.logicalMaxWidth() ?: return 0
        return (logicalWidth * screenDensity.toDouble()).roundToInt()
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        super.onMeasure(widthMeasureSpec, heightMeasureSpec)
        val resolvedWidth = resolveSize(measureWidth(), widthMeasureSpec)
        val resolvedHeight = resolveSize(measureHeight(), heightMeasureSpec)
        setMeasuredDimension(resolvedWidth, resolvedHeight)
        selectionOverlay.measure(MeasureSpec.makeMeasureSpec(resolvedWidth, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(resolvedHeight, MeasureSpec.EXACTLY))
    }

    override fun onLayout(changed: Boolean, left: Int, top: Int, right: Int, bottom: Int) {
        super.onLayout(changed, left, top, right, bottom)
        val y = kotlin.math.ceil(summaryContentHeight * screenDensity).toInt()
        summaryButton?.layout(0, y, width, y + kotlin.math.ceil(44 * screenDensity).toInt())
    }

    override fun drawChild(canvas: Canvas, child: View, drawingTime: Long): Boolean {
        if (summaryLineLimit == 0 || !summaryInfo.truncated || child === summaryButton) return super.drawChild(canvas, child, drawingTime)
        val saved = canvas.save()
        canvas.clipRect(0f, 0f, width.toFloat(), summaryContentHeight * screenDensity)
        val result = super.drawChild(canvas, child, drawingTime)
        canvas.restoreToCount(saved)
        return result
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        if (w > 0 && w != oldw) requestRelayout(w.toDouble() / screenDensity.toDouble())
    }

    private fun requestRelayout(logicalWidth: Double, force: Boolean = false) {
        val source = document ?: return
        if (!logicalWidth.isFinite() || logicalWidth <= 0 || (!force && pendingAppearance == null && abs(source.param.logicalMaxWidth() - logicalWidth) <= 0.5)) return
        rebuild(pendingAppearance ?: source.param, pendingAppearance != null, logicalWidth)
    }

    /** Rebuilds this view's content at its current width; param supplies typography and colors.
     * Completion runs once on the main thread. The view owns accepted documents, including handler results.
     * The host supplies resolved colors; the SDK does not observe system theme changes.
     * Replace active streams using the new parameters and accumulated source before applying further updates.
     * Nonempty customElements replaces attachment factories; an empty list preserves the current factories.
     * A failed, dropped or superseded request reports false and does not replace the current document.
     */
    fun updateAppearance(param: MarklineParam, completion: ((Boolean) -> Unit)? = null) {
        check(Looper.myLooper() == Looper.getMainLooper()) { "Appearance updates must run on the main thread" }
        val source = document
        if (source == null) { completion?.invoke(false); return }
        val logicalWidth = if (width > 0) width.toDouble() / screenDensity else source.param.logicalMaxWidth()
        rebuild(param, true, logicalWidth, completion)
    }

    // A handler may return a borrowed/current document, including on a stale request.
    private fun closeUnadopted(candidate: MarklineDocument?, source: MarklineDocument) {
        if (candidate !== document && candidate !== source) candidate?.close()
    }

    private fun rebuild(requestedParam: MarklineParam, appearance: Boolean, requestedWidth: Double, completion: ((Boolean) -> Unit)? = null) {
        willRebuildHandler?.invoke()
        val source = document ?: run { completion?.invoke(false); return }
        val nextParam = requestedParam.copyParam(
            content = source.sourceContent(),
            maxWidth = MLSize(requestedWidth.toFloat(), TypedValue.COMPLEX_UNIT_DIP),
            layoutStyle = requestedParam.layoutStyle ?: source.param.layoutStyle ?: MarklineConfig.snapshot(),
            customElements = if (appearance) requestedParam.customElements.ifEmpty { source.param.customElements } else requestedParam.customElements,
            sourceEnd = source.presentationSourceEnd()
        )
        if (appearance) pendingAppearance = nextParam
        val logicalWidth = nextParam.logicalMaxWidth()
        val interaction = interactionGeneration
        val handler = relayoutHandler
        val request = relayoutCoordinator.request(logicalWidth, handler != null)
        var completed = false
        val adopt: (MarklineDocument?) -> Unit = { rebuilt ->
            mainHandler.post {
                if (completed) {
                    closeUnadopted(rebuilt, source)
                } else {
                    completed = true
                    val contextCurrent = document === source && interactionGeneration == interaction &&
                        (width <= 0 || abs(width.toDouble() / screenDensity - logicalWidth) <= 0.5)
                    val state = relayoutCoordinator.complete(request, contextCurrent, rebuilt != null && rebuilt !== source)
                    val accepted = state == MarklineRelayoutState.ADOPTED && rebuilt != null
                    if (accepted) mountDocument(requireNotNull(rebuilt), true)
                    else {
                        closeUnadopted(rebuilt, source)
                        if (relayoutCoordinator.isCurrent(request)) pendingAppearance = null
                    }
                    completion?.invoke(accepted)
                }
            }
        }
        if (request.action == MarklineRelayoutAction.HOST_HANDLER && handler != null) {
            try {
                if (appearance) handler.rebuild(source, nextParam, adopt) else handler.rebuild(source, logicalWidth, adopt)
            } catch (_: Exception) { adopt(null) }
            return
        }
        val dropped = relayoutExecutor.execute(object : MarklineDroppableTask {
            override fun run() {
                if (!relayoutCoordinator.markBuilding(request)) { adopt(null); return }
                try { adopt(MarklineEngine.buildDocument(nextParam)) } catch (_: Exception) { adopt(null) }
            }
            override fun onDropped() { adopt(null) }
        })
        if (dropped) relayoutCoordinator.noteDropped()
    }

    override fun onDetachedFromWindow() {
        RetryImageLayout.pauseRequestsIn(this)
        pendingAppearance = null
        MarklineEngine.removeImageSizeListener(imageSizeListener)
        cancelSelection()
        interactionGeneration += 1
        touchStartGeneration = null
        relayoutCoordinator.noteDropped(relayoutExecutor.shutdownNow())
        relayoutCoordinator.detach()
        g2.releaseCommittedTextBitmap()
        super.onDetachedFromWindow()
    }

    override fun onAttachedToWindow() {
        super.onAttachedToWindow()
        MarklineEngine.addImageSizeListener(imageSizeListener)
        if (relayoutExecutor.isShutdown()) {
            relayoutExecutor = MarklineLatestOnlyExecutor("markline-relayout")
        }
        val current = document
        if (current != null && current.hasCustomViews() && !current.hasHostDefinedCustomViews()) {
            val logicalWidth = if (width > 0) width.toDouble() / screenDensity.toDouble() else current.param.logicalMaxWidth()
            requestRelayout(logicalWidth, true)
        }
    }

    /**
     * Clears the rendered document and releases documents created for stream updates or relayout.
     * Internal child hosts leave their containing SDK view responsible for closing documents.
     */
    fun release() {
        check(Looper.myLooper() == Looper.getMainLooper()) { "MarklineView.release() must run on the main thread" }
        clearSearchHighlights()
        RetryImageLayout.cancelRequestsIn(this)
        pendingAppearance = null
        cancelSelection()
        interactionGeneration += 1
        touchStartGeneration = null
        relayoutCoordinator.noteDropped(relayoutExecutor.shutdownNow())
        relayoutCoordinator.detach()
        internallyOwnedDocument?.close()
        internallyOwnedDocument = null
        document = null
        calculatedSummaryLimit = -1
        summaryInfo = MarklineSummary("", 0f, 0, false)
        blockContainers.clear()
        blockContainerOffsets.clear()
        g2.clearMountedViews()
        removeAllViews()
        g2.releaseCommittedTextBitmap()
        accessibilityHelper.refresh()
        requestLayout()
        invalidate()
    }

    override fun onDraw(canvas: Canvas) {
        val document = document ?: return

        g2.beginViewMountTransaction()

        canvas.save()
        if (summaryLineLimit > 0 && summaryInfo.truncated) canvas.clipRect(0f, 0f, width.toFloat(), summaryContentHeight * screenDensity)
        if (!g2.clipToVisibleViewport(canvas)) {
            canvas.restore()
            return
        }
        if (document.param.backgroundColor != Color.TRANSPARENT) {
            bgPaint.color = document.param.backgroundColor
            canvas.drawRect(0F, 0F, width.toFloat(), height.toFloat(), bgPaint)
        }
        g2.setCanvas(canvas)
        canvas.scale(screenDensity, screenDensity)
        val publishable = document.paintMain(g2, 0, 0)
        canvas.restore()

        g2.finishViewMountTransaction(publishable)

    }

    override fun dispatchDraw(canvas: Canvas) {
        // Native images are mounted above body drawing; selection must cover them too.
        if (selectionOverlay.hasSelection && getChildAt(childCount - 1) !== selectionOverlay) {
            selectionOverlay.bringToFront()
        }
        super.dispatchDraw(canvas)
        val visible = Rect()
        if (searchMatches.isEmpty() || !getLocalVisibleRect(visible)) return
        val saved = canvas.save()
        canvas.clipRect(visible)
        if (summaryLineLimit > 0 && summaryInfo.truncated) canvas.clipRect(0f, 0f, width.toFloat(), summaryContentHeight * screenDensity)
        fun drawMatch(match: MarklineSelectionSnapshot, color: Int) {
            searchPaint.color = color
            for (fragment in match.fragments) projectSelectionRect(fragment, false)?.let { canvas.drawRect(it, searchPaint) }
        }
        for ((index, match) in searchMatches.withIndex()) {
            if (index != activeSearchResultIndex) drawMatch(match, Color.argb(77, 255, 217, 0))
        }
        searchMatches.getOrNull(activeSearchResultIndex)?.let { drawMatch(it, Color.argb(115, 255, 140, 0)) }
        canvas.restoreToCount(saved)
    }

    /** Search highlights do not change selection, scroll position or document ownership. */
    @JvmOverloads fun highlightText(query: String, caseSensitive: Boolean = true, limit: Int = 1000): Int {
        check(Looper.myLooper() == Looper.getMainLooper())
        if (isSummaryCollapsed) return 0
        val source = document ?: return 0
        applySearchResults(source, source.findText(query, caseSensitive, limit))
        return searchMatches.size
    }

    /** Main-thread adoption of unmodified worker results. Rejects closed or replaced source documents. */
    fun applySearchResults(source: MarklineDocument, matches: List<MarklineSelectionSnapshot>): Boolean {
        check(Looper.myLooper() == Looper.getMainLooper())
        if (document !== source || source.getDocumentGeneration() == 0L || isSummaryCollapsed) return false
        searchMatches = matches.take(10000)
        activeSearchResultIndex = -1
        return true
    }

    /** Clears search highlights while preserving the document and any text selection. */
    fun clearSearchHighlights() {
        check(Looper.myLooper() == Looper.getMainLooper())
        searchMatches = emptyList()
        activeSearchResultIndex = -1
    }

    override fun dispatchTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_DOWN && selectionOverlay.hasSelection) {
            selectionOverlay.handleAt(event.x, event.y)?.let { beginHandleDrag(it) }
        }
        if (selectionGestureMode == MarklineSelectionGestureMode.NONE) selectionGestureDetector.onTouchEvent(event)
        return super.dispatchTouchEvent(event)
    }

    override fun onInterceptTouchEvent(event: MotionEvent): Boolean {
        if (isSummaryCollapsed) return summaryButton?.let { event.y < it.top || event.y >= it.bottom } ?: true
        return selectionGestureMode != MarklineSelectionGestureMode.NONE || super.onInterceptTouchEvent(event)
    }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        if (selectionGestureMode != MarklineSelectionGestureMode.NONE) {
            when (e.actionMasked) {
                MotionEvent.ACTION_MOVE -> {
                    autoScrollViewPoint.set(e.x, e.y)
                    updateSelectionAutoScroll(e.x, e.y)
                    dispatchSelection(MarklineSelectionPhase.CHANGE, documentPointForViewPoint(e.x, e.y))
                }
                MotionEvent.ACTION_UP -> {
                    stopSelectionAutoScroll()
                    dispatchSelection(MarklineSelectionPhase.END, documentPointForViewPoint(e.x, e.y))
                    finishSelectionGesture()
                }
                MotionEvent.ACTION_CANCEL -> cancelSelection()
            }
            return true
        }
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                touchStartGeneration = interactionGeneration
                return true
            }
            MotionEvent.ACTION_CANCEL -> {
                touchStartGeneration = null
                return true
            }
            MotionEvent.ACTION_UP -> {
                val capturedGeneration = touchStartGeneration
                touchStartGeneration = null
                if (capturedGeneration == null || capturedGeneration != interactionGeneration) return false
            }
            else -> return true
        }

        return performTapAtDocumentPoint(e.x / screenDensity, e.y / screenDensity)
    }

    private fun performTapAtDocumentPoint(x: Float, y: Float): Boolean {
        if (isSummaryCollapsed) { summaryExpanded = true; return true }
        if (selectionOverlay.hasSelection) {
            cancelSelection()
            return true
        }
        val document = document ?: return false
        val event = document.createActivateEvent(x, y, MarklineEventOrigin.TOUCH) ?: return false
        return dispatchActivateEvent(document, event)
    }

    private fun isImageRetryAtPoint(group: ViewGroup, x: Float, y: Float): Boolean {
        for (index in 0 until group.childCount) {
            val child = group.getChildAt(index)
            if (child is RetryImageLayout && child.loadState == RetryImageLayout.LoadState.Failed) {
                val bounds = Rect()
                if (child.getLocalVisibleRect(bounds)) {
                    offsetDescendantRectToMyCoords(child, bounds)
                    if (bounds.contains(x.toInt(), y.toInt())) return true
                }
            }
            if (child is ViewGroup && isImageRetryAtPoint(child, x, y)) return true
        }
        return false
    }

    private fun beginSelectionAtViewPoint(x: Float, y: Float) {
        if (document == null || selectionGestureMode != MarklineSelectionGestureMode.NONE || isSummaryCollapsed) return
        if (isImageRetryAtPoint(this, x, y)) return
        val hitHost = blockContainerAtViewPoint(x, y)
        if (hitHost != null && y < hitHost.y + hitHost.spec.headerHeight * screenDensity) return
        cancelSelection()
        selectionStartGeneration = interactionGeneration
        lockedSelectionHost = hitHost
        val point = documentPointForViewPoint(x, y)
        selectionAnchor = PointF(point.x, point.y)
        selectionFocus = PointF(point.x, point.y)
        selectionGestureMode = MarklineSelectionGestureMode.EXTEND
        parent?.requestDisallowInterceptTouchEvent(true)
        if (!dispatchSelection(MarklineSelectionPhase.START, point)) finishSelectionGesture()
    }

    private fun beginHandleDrag(handle: MarklineSelectionHandle) {
        val snapshot = selectionOverlay.currentSnapshot ?: return
        hideSelectionActionMode()
        selectionStartGeneration = interactionGeneration
        val movingPosition = if (handle == MarklineSelectionHandle.START) snapshot.startPosition else snapshot.endPosition
        val fixedPosition = if (handle == MarklineSelectionHandle.START) snapshot.endPosition else snapshot.startPosition
        lockedSelectionHost = blockContainers[movingPosition.blockContainerIdentifier]
        selectionAnchor = PointF(fixedPosition.caretRect.x + fixedPosition.caretRect.width * 0.5f, fixedPosition.caretRect.y + fixedPosition.caretRect.height * 0.5f)
        selectionGestureMode = MarklineSelectionGestureMode.HANDLE
        parent?.requestDisallowInterceptTouchEvent(true)
    }

    private fun dispatchSelection(phase: MarklineSelectionPhase, focusPoint: PointF): Boolean {
        val currentDocument = document ?: return false
        if (phase != MarklineSelectionPhase.START && selectionStartGeneration != interactionGeneration) {
            cancelSelection()
            return false
        }
        val event = currentDocument.createSelectionEvent(selectionAnchor.x, selectionAnchor.y, focusPoint.x, focusPoint.y, phase)
        if (event == null) {
            clearSelectionUi()
            finishSelectionGesture()
            return false
        }
        val disposition = listener?.onEvent(this, event) ?: MarklineEventDisposition.CONTINUE
        if (document !== currentDocument || selectionStartGeneration != interactionGeneration) return false
        if (disposition != MarklineEventDisposition.CONTINUE && phase != MarklineSelectionPhase.CANCEL) {
            currentDocument.createSelectionEvent(event.anchorPoint.x, event.anchorPoint.y, event.focusPoint.x, event.focusPoint.y, MarklineSelectionPhase.CANCEL)
            clearSelectionUi()
            finishSelectionGesture()
            return false
        }
        selectionAnchor = PointF(event.anchorPoint.x, event.anchorPoint.y)
        selectionFocus = PointF(event.focusPoint.x, event.focusPoint.y)
        if (phase == MarklineSelectionPhase.CANCEL) clearSelectionUi() else selectionOverlay.bind(event.snapshot)
        if (phase == MarklineSelectionPhase.END) showSelectionActionMode()
        return true
    }

    /** Selects all rendered text, including horizontally scrolling content. Call on the main thread. */
    fun selectAllText(): Boolean {
        check(Looper.myLooper() == Looper.getMainLooper())
        if (isSummaryCollapsed) return false
        val source = document ?: return false
        cancelSelection()
        val generation = interactionGeneration
        val event = source.createSelectAllEvent() ?: return false
        val disposition = listener?.onEvent(this, event) ?: MarklineEventDisposition.CONTINUE
        if (disposition != MarklineEventDisposition.CONTINUE || document !== source || interactionGeneration != generation) {
            source.createSelectionEvent(0f, 0f, 0f, 0f, MarklineSelectionPhase.CANCEL, MarklineEventOrigin.PROGRAMMATIC)
            return false
        }
        selectionAnchor = PointF(event.anchorPoint.x, event.anchorPoint.y)
        selectionFocus = PointF(event.focusPoint.x, event.focusPoint.y)
        selectionStartGeneration = generation
        selectionOverlay.bind(event.snapshot)
        showSelectionActionMode()
        return true
    }

    /** Clears selection geometry, handles and menu; safe when no selection is active. */
    fun cancelSelection() {
        check(Looper.myLooper() == Looper.getMainLooper())
        stopSelectionAutoScroll()
        val currentDocument = document
        if (currentDocument != null && selectionOverlay.hasSelection) {
            currentDocument.createSelectionEvent(selectionAnchor.x, selectionAnchor.y, selectionFocus.x, selectionFocus.y, MarklineSelectionPhase.CANCEL)?.let { listener?.onEvent(this, it) }
        }
        clearSelectionUi()
        finishSelectionGesture()
    }

    /** Copies the complete code body from the currently bound publication. Call on the main thread. */
    fun copyCodeBlock(identifier: String): Boolean {
        check(Looper.myLooper() == Looper.getMainLooper())
        if (isSummaryCollapsed) return false
        val current = document ?: return false
        if (current.getDocumentGeneration() == 0L) return false
        val spec = blockContainers[identifier]?.spec?.takeIf { it.kind == MarklineBlockContainerKind.CODE_BLOCK } ?: return false
        val clipboard = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
        clipboard.setPrimaryClip(ClipData.newPlainText(null, spec.codeText))
        return true
    }

    /** Scrolls a current heading identifier or #fragment inside a vertical ScrollView/NestedScrollView. */
    @JvmOverloads fun scrollToAnchor(anchor: String, animated: Boolean = true): Boolean {
        check(Looper.myLooper() == Looper.getMainLooper())
        if (isSummaryCollapsed) return false
        if (height <= 0 || parent == null) return false
        val identifier = if (anchor.startsWith("#")) Uri.decode(anchor.substring(1)) else anchor
        val source = document ?: return false
        val generation = interactionGeneration
        val heading = source.getHeadings().firstOrNull { it.identifier == identifier } ?: return false
        var ancestor = parent
        while (ancestor is View) {
            if ((ancestor is ScrollView || ancestor is NestedScrollView) && ancestor.height > 0 && (ancestor.canScrollVertically(-1) || ancestor.canScrollVertically(1))) {
                val scroll = ancestor as ViewGroup
                val rect = Rect((heading.x * screenDensity).toInt(), (heading.y * screenDensity).toInt(),
                    ((heading.x + heading.width) * screenDensity).toInt(), ((heading.y + heading.height) * screenDensity).toInt())
                scroll.offsetDescendantRectToMyCoords(this, rect)
                val child = scroll.getChildAt(0) ?: return false
                val params = child.layoutParams as? ViewGroup.MarginLayoutParams
                val maximum = max(0, child.height + (params?.topMargin ?: 0) + (params?.bottomMargin ?: 0) - scroll.height + scroll.paddingTop + scroll.paddingBottom)
                val y = (rect.top - scroll.paddingTop).coerceIn(0, maximum)
                cancelSelection()
                if (document !== source || interactionGeneration != generation || source.getDocumentGeneration() == 0L) return false
                var currentParent = parent
                while (currentParent != null && currentParent !== scroll) currentParent = currentParent.parent
                if (currentParent !== scroll) return false
                when (scroll) {
                    is ScrollView -> if (animated) scroll.smoothScrollTo(scroll.scrollX, y) else scroll.scrollTo(scroll.scrollX, y)
                    is NestedScrollView -> if (animated) scroll.smoothScrollTo(scroll.scrollX, y) else scroll.scrollTo(scroll.scrollX, y)
                }
                return true
            }
            ancestor = (ancestor as View).parent
        }
        return false
    }

    private fun clearSelectionUi() {
        hideSelectionActionMode()
        selectionOverlay.bind(null)
    }

    private fun finishSelectionGesture() {
        stopSelectionAutoScroll()
        selectionGestureMode = MarklineSelectionGestureMode.NONE
        lockedSelectionHost = null
        parent?.requestDisallowInterceptTouchEvent(false)
    }

    private fun blockContainerAtViewPoint(x: Float, y: Float): BlockContainerView? {
        return blockContainers.values.firstOrNull { host -> x >= host.x && x <= host.x + host.width && y >= host.y && y <= host.y + host.height }
    }

    private fun documentPointForViewPoint(x: Float, y: Float): PointF {
        val locked = lockedSelectionHost
        val host = if (locked != null && y >= locked.y - 24f * screenDensity && y <= locked.y + locked.height + 24f * screenDensity) locked else blockContainerAtViewPoint(x, y)
        if (host == null) return PointF(x / screenDensity, y / screenDensity)
        val localX = (x - host.x).coerceIn(host.spec.pinnedLeadingWidth * screenDensity, host.width.toFloat())
        val localY = (y - host.y).coerceIn(host.spec.headerHeight * screenDensity, host.height.toFloat())
        return PointF(host.spec.x + (host.scrollView.scrollX + localX) / screenDensity, host.spec.y + (host.scrollView.scrollY + localY) / screenDensity)
    }

    internal fun playbackOverlayRect(rect: RectF, identifier: String): RectF? {
        val host = blockContainers[identifier] ?: return null
        val projected = RectF(rect)
        projected.offset(-host.scrollView.scrollX / screenDensity, -host.scrollView.scrollY / screenDensity)
        val viewport = RectF(host.x / screenDensity + host.spec.pinnedLeadingWidth, host.y / screenDensity + host.spec.headerHeight,
            (host.x + host.width) / screenDensity, (host.y + host.height) / screenDensity)
        return projected.takeIf { viewport.contains(it) }
    }

    private fun projectSelectionRect(rect: MarklineSelectionRect, caret: Boolean): RectF? {
        if (rect.blockContainerIdentifier.isEmpty()) return RectF(rect.x * screenDensity, rect.y * screenDensity, (rect.x + rect.width) * screenDensity, (rect.y + rect.height) * screenDensity)
        val host = blockContainers[rect.blockContainerIdentifier] ?: return null
        val projected = RectF(host.x + (rect.x - host.spec.x) * screenDensity - host.scrollView.scrollX, host.y + (rect.y - host.spec.y) * screenDensity - host.scrollView.scrollY, host.x + (rect.x + rect.width - host.spec.x) * screenDensity - host.scrollView.scrollX, host.y + (rect.y + rect.height - host.spec.y) * screenDensity - host.scrollView.scrollY)
        val viewport = RectF(host.x + host.spec.pinnedLeadingWidth * screenDensity, host.y + host.spec.headerHeight * screenDensity, host.x + host.width, host.y + host.height)
        if (!caret) return if (projected.intersect(viewport)) projected else null
        if (projected.bottom <= viewport.top || projected.top >= viewport.bottom) return null
        val x = projected.centerX().coerceIn(viewport.left, viewport.right)
        return RectF(x, projected.top.coerceAtLeast(viewport.top), x + screenDensity, projected.bottom.coerceAtMost(viewport.bottom))
    }

    private fun updateSelectionAutoScroll(x: Float, y: Float) {
        stopSelectionAutoScroll()
        autoScrollViewPoint = PointF(x, y)
        val host = lockedSelectionHost
        if (host != null && y >= host.y - 24f * screenDensity && y <= host.y + host.height + 24f * screenDensity) {
            val edge = minOf(36f * screenDensity, host.width * 0.25f)
            val maximum = (host.scrollView.getChildAt(0)?.width ?: host.width) - host.width
            autoScrollPixelsPerFrame = when {
                edge <= 0 -> 0
                x < host.x + edge && host.scrollView.scrollX > 0 -> -(4f * screenDensity * ((host.x + edge - x) / edge).coerceIn(0f, 1f)).roundToInt()
                x > host.x + host.width - edge && host.scrollView.scrollX < maximum -> (4f * screenDensity * ((x - host.x - host.width + edge) / edge).coerceIn(0f, 1f)).roundToInt()
                else -> 0
            }
        }
        val visible = Rect()
        if (getLocalVisibleRect(visible) && x >= visible.left - 24 * screenDensity && x <= visible.right + 24 * screenDensity) {
            val edge = minOf(36f * screenDensity, visible.height() * 0.25f)
            val direction = when { y < visible.top + edge -> -1; y > visible.bottom - edge -> 1; else -> 0 }
            var ancestor = parent as? View
            while (direction != 0 && edge > 0 && ancestor != null) {
                if (ancestor.isEnabled && ancestor.canScrollVertically(direction)) {
                    val strength = if (direction < 0) (visible.top + edge - y) / edge else (y - visible.bottom + edge) / edge
                    autoScrollVerticalPixelsPerFrame = direction * (4f * screenDensity * strength.coerceIn(0f, 1f)).roundToInt()
                    verticalAutoScrollHost = ancestor
                    break
                }
                ancestor = ancestor.parent as? View
            }
        }
        if (autoScrollPixelsPerFrame != 0 || autoScrollVerticalPixelsPerFrame != 0) ViewCompat.postOnAnimation(this, selectionAutoScroll)
    }

    private fun stopSelectionAutoScroll() {
        removeCallbacks(selectionAutoScroll)
        autoScrollPixelsPerFrame = 0
        autoScrollVerticalPixelsPerFrame = 0
        verticalAutoScrollHost = null
    }

    private fun showSelectionActionMode() {
        hideSelectionActionMode()
        if (!selectionOverlay.hasSelection || selectionOverlay.selectedText.isEmpty()) return
        val source = document
        val generation = interactionGeneration
        val customActions = mutableMapOf<Int, String>()
        fun populate(menu: Menu) {
            menu.clear()
            customActions.clear()
            menu.add(0, android.R.id.copy, 0, android.R.string.copy).setShowAsAction(MenuItem.SHOW_AS_ACTION_ALWAYS)
            menu.add(0, android.R.id.selectAll, 1, android.R.string.selectAll)
            menu.add(0, android.R.id.button2, 2, android.R.string.cancel)
            selectionActions.distinctBy { it.identifier }.forEachIndexed { index, action ->
                val id = 0x10000 + index
                customActions[id] = action.identifier
                menu.add(0, id, index + 3, action.title)
            }
        }
        val callback = object : ActionMode.Callback {
            override fun onCreateActionMode(mode: ActionMode, menu: Menu): Boolean {
                populate(menu)
                return true
            }
            override fun onPrepareActionMode(mode: ActionMode, menu: Menu): Boolean { populate(menu); return true }
            override fun onActionItemClicked(mode: ActionMode, item: MenuItem): Boolean {
                if (!selectionOverlay.hasSelection || selectionActionMode !== mode || document !== source || interactionGeneration != generation) return false
                if (item.itemId == android.R.id.selectAll) return selectAllText()
                val custom = customActions[item.itemId]?.takeIf { id -> selectionActions.any { it.identifier == id } }
                if (item.itemId != android.R.id.copy && item.itemId != android.R.id.button2 && custom == null) return false
                val text = selectedText
                if (item.itemId == android.R.id.copy) {
                    val clipboard = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                    clipboard.setPrimaryClip(ClipData.newPlainText(null, text))
                }
                cancelSelection()
                if (custom != null) selectionActionHandler?.invoke(custom, text)
                return true
            }
            override fun onDestroyActionMode(mode: ActionMode) {
                if (selectionActionMode !== mode) return
                selectionActionMode = null
                val snapshot = selectionOverlay.currentSnapshot
                if (!suppressActionModeCancellation && snapshot != null) mainHandler.post {
                    if (document === source && interactionGeneration == generation && selectionOverlay.currentSnapshot === snapshot) cancelSelection()
                }
            }
        }
        selectionActionMode = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) startActionMode(callback, ActionMode.TYPE_FLOATING) else startActionMode(callback)
    }

    private fun hideSelectionActionMode() {
        val mode = selectionActionMode ?: return
        suppressActionModeCancellation = true
        mode.finish()
        selectionActionMode = null
        suppressActionModeCancellation = false
    }

    private fun accessibilityInfo(event: MarklineActivateEvent, decision: MarklineDefaultActionDecision): MutableMap<String, Any> {
        val target = event.target
        val info = mutableMapOf<String, Any>(
            "targetFrameId" to target.identifier,
            "sourceStart" to target.sourceStart,
            "sourceEnd" to target.sourceEnd,
            "documentGeneration" to event.documentGeneration,
            "eventSequence" to event.sequence
        )
        target.url?.takeIf { it.isNotEmpty() }?.let { info["url"] = it }
        target.label?.takeIf { it.isNotEmpty() }?.let { info["label"] = it }
        target.taskMark?.takeIf { it.isNotEmpty() }?.let { info["taskMark"] = it }
        info["defaultActionStatus"] = decision.status
        info["defaultPrevented"] = decision.status == MarklineDefaultActionStatus.PREVENTED
        return info
    }

    private fun dispatchActivateEvent(document: MarklineDocument, event: MarklineActivateEvent, accessibilityNode: MarklineAccessibilityNode? = null, accessibilityAction: MarklineAccessibilityAction? = null, accessibilitySequence: Long = 0L): Boolean {
        if (event.target.role == MarklineEventTargetRole.NONE) return false
        val disposition = listener?.onEvent(this, event) ?: MarklineEventDisposition.CONTINUE
        val decision = document.completeActivateEvent(event, disposition) ?: return false
        listener?.onDefaultAction(this, event, decision)
        if (accessibilityNode != null && accessibilityAction != null) {
            val info = accessibilityInfo(event, decision)
            info["snapshotRevision"] = accessibilityNode.snapshotRevision
            info["interactionGeneration"] = interactionGeneration
            info["sequence"] = accessibilitySequence
            if (listener?.didPerformAccessibilityAction(this, accessibilityAction, accessibilityNode, info) == true) return true
        }
        return true
    }

    override fun dispatchHoverEvent(event: MotionEvent): Boolean {
        return accessibilityHelper.dispatchHoverEvent(event) || super.dispatchHoverEvent(event)
    }

    private fun performAccessibilityAction(node: MarklineAccessibilityNode, action: MarklineAccessibilityAction, sequence: Long): Boolean {
        if (action == MarklineAccessibilityAction.TOGGLE_SUMMARY) { summaryExpanded = !summaryExpanded; return true }
        if (action != MarklineAccessibilityAction.ACTIVATE && action != MarklineAccessibilityAction.OPEN && action != MarklineAccessibilityAction.TOGGLE) {
            val info = mutableMapOf<String, Any>(
                "url" to node.url.orEmpty(),
                "targetFrameId" to node.nodeId,
                "sourceStart" to node.sourceStart,
                "sourceEnd" to node.sourceEnd,
                "snapshotRevision" to node.snapshotRevision,
                "interactionGeneration" to interactionGeneration,
                "sequence" to sequence
            )
            if (listener?.didPerformAccessibilityAction(this, action, node, info) == true) return true
            if (action == MarklineAccessibilityAction.COPY_CODE) return node.blockContainerIdentifier?.let(::copyCodeBlock) == true
            if (action == MarklineAccessibilityAction.RETRY_IMAGE) return retryImagesForNode(node).singleOrNull()?.performRetry() == true
            if (action == MarklineAccessibilityAction.COPY && node.actions.contains(MarklineAccessibilityAction.COPY)) {
                val clipboard = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                clipboard.setPrimaryClip(ClipData.newPlainText(null, node.label.orEmpty()))
                return true
            }
            return false
        }
        val currentDocument = document ?: return false
        if (node.targetIdentifier < 0) return false
        val event = currentDocument.createActivateEventForTarget(node.targetIdentifier, MarklineEventOrigin.ACCESSIBILITY) ?: return false
        return dispatchActivateEvent(currentDocument, event, node, action, sequence)
    }
}
