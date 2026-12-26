//
//  MarklineAccessibilityHelper.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.view

import com.tsuijunxi.markline.api.MarklineAccessibilityAction
import com.tsuijunxi.markline.api.MarklineAccessibilityNode
import com.tsuijunxi.markline.api.MarklineAccessibilityRole

import android.content.Context
import android.graphics.Rect
import android.os.Bundle
import android.os.Looper
import android.view.View
import android.view.accessibility.AccessibilityEvent
import android.view.accessibility.AccessibilityManager
import android.view.accessibility.AccessibilityNodeInfo
import androidx.core.view.accessibility.AccessibilityNodeInfoCompat
import androidx.customview.widget.ExploreByTouchHelper
import com.tsuijunxi.markline.native_.utils.screenDensity

private const val MARKLINE_ACTION_SHOW_ON_SCREEN = 16908342

internal class MarklineAccessibilityHelper(
    host: View,
    private val nodes: () -> List<MarklineAccessibilityNode>,
    private val performAction: (MarklineAccessibilityNode, MarklineAccessibilityAction, Long) -> Boolean,
    private val publication: () -> Long = { 0L }
) : ExploreByTouchHelper(host) {
    private val hostView = host
    private val accessibilityManager =
        host.context.getSystemService(Context.ACCESSIBILITY_SERVICE) as? AccessibilityManager
    private var actionSequence = 0L
    private var lastNotificationKey: String? = null
    private var publicationId = Long.MIN_VALUE
    private var nextVirtualId = 1
    private val ids = mutableMapOf<NodeIdentity, Int>()
    private var entries = linkedMapOf<Int, MarklineAccessibilityNode>()
    private data class NodeIdentity(val id: Int, val target: Int, val host: Long, val stable: String?, val role: MarklineAccessibilityRole, val start: Int, val end: Int, val actions: List<MarklineAccessibilityAction>)

    private fun shouldNotify(node: MarklineAccessibilityNode, action: MarklineAccessibilityAction, sequence: Long): Boolean {
        if (!action.isClickAction) return false
        val key = "${node.hostId}|${node.nodeId}|${node.snapshotRevision}|$action|$sequence"
        if (key == lastNotificationKey) return false
        lastNotificationKey = key
        return true
    }

    fun refresh() {
        // Queries read the current nodes on demand. Keep eager reconciliation for either focus.
        if (accessibilityManager?.isEnabled == false &&
            keyboardFocusedVirtualViewId == INVALID_ID &&
            accessibilityFocusedVirtualViewId == INVALID_ID
        ) {
            syncPublication()
            return
        }
        readEntries()
        invalidateRoot()
    }

    override fun getVirtualViewAt(x: Float, y: Float): Int {
        var target = INVALID_ID
        for ((id, node) in readEntries()) {
            if (x >= node.x * screenDensity && x <= (node.x + node.width) * screenDensity &&
                y >= node.y * screenDensity && y <= (node.y + node.height) * screenDensity) target = id
        }
        return target
    }

    override fun getVisibleVirtualViews(virtualViewIds: MutableList<Int>) {
        virtualViewIds.addAll(readEntries().keys)
    }

    override fun onPopulateEventForVirtualView(virtualViewId: Int, event: AccessibilityEvent) {
        findNode(virtualViewId)?.label?.takeIf { it.isNotBlank() }?.let { event.contentDescription = it }
    }

    @Suppress("DEPRECATION")
    override fun onPopulateNodeForVirtualView(virtualViewId: Int, node: AccessibilityNodeInfoCompat) {
        val currentEntries = readEntries()
        val source = currentEntries[virtualViewId] ?: run {
            node.contentDescription = ""
            node.isEnabled = false
            node.isFocusable = false
            node.setBoundsInParent(Rect())
            return
        }
        val image = source.imageResourceUrls.isNotEmpty() && source.role != MarklineAccessibilityRole.BUTTON
        node.className = if (image) "android.widget.ImageView" else className(source.role)
        if (image && source.role == MarklineAccessibilityRole.LINK) node.roleDescription = "Link"
        node.contentDescription = source.label.orEmpty()
        node.isEnabled = true
        node.isFocusable = true
        node.isClickable = source.interactive
        node.isHeading = source.headingLevel > 0
        node.isCheckable = source.role == MarklineAccessibilityRole.TASK
        node.isChecked = source.checked
        var previousId = INVALID_ID
        for (id in currentEntries.keys) {
            if (id == virtualViewId) break
            previousId = id
        }
        if (previousId != INVALID_ID) node.setTraversalAfter(hostView, previousId)
        node.setBoundsInParent(
            Rect(
                (source.x * screenDensity).toInt(),
                (source.y * screenDensity).toInt(),
                ((source.x + source.width) * screenDensity).toInt(),
                ((source.y + source.height) * screenDensity).toInt()
            )
        )
        if (source.actions.any { it.isClickAction }) {
            node.addAction(AccessibilityNodeInfoCompat.ACTION_CLICK)
        }
        if (source.actions.contains(MarklineAccessibilityAction.COPY)) node.addAction(AccessibilityNodeInfoCompat.ACTION_COPY)
        if (source.actions.contains(MarklineAccessibilityAction.INSPECT)) node.addAction(AccessibilityNodeInfoCompat.AccessibilityActionCompat.ACTION_SHOW_ON_SCREEN)
    }

    override fun onPerformActionForVirtualView(virtualViewId: Int, action: Int, arguments: Bundle?): Boolean {
        val source = findNode(virtualViewId) ?: return false
        val current = readNodes().firstOrNull { sameTargetIdentity(source, it) } ?: return false
        val actionName = when (action) {
            AccessibilityNodeInfo.ACTION_CLICK -> when {
                current.actions.contains(MarklineAccessibilityAction.TOGGLE) -> MarklineAccessibilityAction.TOGGLE
                current.actions.contains(MarklineAccessibilityAction.OPEN) -> MarklineAccessibilityAction.OPEN
                current.actions.contains(MarklineAccessibilityAction.ACTIVATE) -> MarklineAccessibilityAction.ACTIVATE
                current.actions.contains(MarklineAccessibilityAction.COPY_CODE) -> MarklineAccessibilityAction.COPY_CODE
                current.actions.contains(MarklineAccessibilityAction.RETRY_IMAGE) -> MarklineAccessibilityAction.RETRY_IMAGE
                current.actions.contains(MarklineAccessibilityAction.TOGGLE_SUMMARY) -> MarklineAccessibilityAction.TOGGLE_SUMMARY
                else -> return false
            }
            AccessibilityNodeInfo.ACTION_COPY -> if (current.actions.contains(MarklineAccessibilityAction.COPY)) MarklineAccessibilityAction.COPY else return false
            MARKLINE_ACTION_SHOW_ON_SCREEN -> if (current.actions.contains(MarklineAccessibilityAction.INSPECT)) MarklineAccessibilityAction.INSPECT else return false
            else -> return false
        }
        val handled = performAction(current, actionName, ++actionSequence)
        if (handled && shouldNotify(current, actionName, actionSequence)) {
            if (findNode(virtualViewId) != null) sendEventForVirtualView(virtualViewId, AccessibilityEvent.TYPE_VIEW_CLICKED) else invalidateRoot()
        }
        return handled
    }

    private fun sameTargetIdentity(captured: MarklineAccessibilityNode, current: MarklineAccessibilityNode): Boolean =
        captured.nodeId == current.nodeId &&
            (captured.hostId == 0L || captured.hostId == current.hostId) &&
            (captured.stableId == null || captured.stableId == current.stableId) &&
            captured.snapshotRevision == current.snapshotRevision &&
            captured.role == current.role &&
            captured.sourceStart == current.sourceStart &&
            captured.sourceEnd == current.sourceEnd

    private fun readNodes(): List<MarklineAccessibilityNode> = if (Looper.myLooper() == Looper.getMainLooper()) nodes().filter { !it.label.isNullOrBlank() && it.width > 0f && it.height > 0f } else emptyList()

    private fun syncPublication() {
        val current = publication()
        if (current == publicationId) return
        ids.clear()
        entries.clear()
        publicationId = current
    }

    private fun readEntries(): Map<Int, MarklineAccessibilityNode> {
        if (Looper.myLooper() != Looper.getMainLooper()) return emptyMap()
        syncPublication()
        val result = linkedMapOf<Int, MarklineAccessibilityNode>()
        for (node in readNodes()) {
            val key = NodeIdentity(node.nodeId, node.targetIdentifier, node.hostId, node.stableId, node.role, node.sourceStart, node.sourceEnd, node.actions.toList())
            var id = ids[key]
            if (id == null) {
                if (nextVirtualId == Int.MAX_VALUE) continue
                id = nextVirtualId++
                ids[key] = id
            }
            result[id] = node
        }
        entries = result
        val focused = accessibilityFocusedVirtualViewId
        if (focused != INVALID_ID && !entries.containsKey(focused)) getAccessibilityNodeProvider(hostView)?.performAction(focused, AccessibilityNodeInfo.ACTION_CLEAR_ACCESSIBILITY_FOCUS, null)
        val keyboardFocus = keyboardFocusedVirtualViewId
        if (keyboardFocus != INVALID_ID && !entries.containsKey(keyboardFocus)) clearKeyboardFocusForVirtualView(keyboardFocus)
        return entries
    }

    private fun findNode(id: Int): MarklineAccessibilityNode? = readEntries()[id]

    private fun className(role: MarklineAccessibilityRole): String = when (role) {
        MarklineAccessibilityRole.LINK -> "android.widget.Button"
        MarklineAccessibilityRole.IMAGE -> "android.widget.ImageView"
        MarklineAccessibilityRole.TASK -> "android.widget.CheckBox"
        MarklineAccessibilityRole.BUTTON -> "android.widget.Button"
        MarklineAccessibilityRole.TEXT, MarklineAccessibilityRole.CODE, MarklineAccessibilityRole.PARAGRAPH, MarklineAccessibilityRole.LINE, MarklineAccessibilityRole.HEADING -> "android.widget.TextView"
        else -> "android.view.View"
    }
}
