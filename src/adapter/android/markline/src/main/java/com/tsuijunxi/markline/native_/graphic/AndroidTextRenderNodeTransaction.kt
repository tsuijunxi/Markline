//
//  AndroidTextRenderNodeTransaction.kt
//  Markline
//
//  Created by tsuijunxi on 12/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import android.annotation.TargetApi
import android.graphics.Canvas
import android.graphics.Matrix
import android.graphics.Rect
import android.graphics.RenderNode

/** Hardware-only staging: failed recordings never replace the last committed display list. */
@TargetApi(29)
internal class AndroidTextRenderNodeTransaction {
    private var committed: RenderNode? = null
    private var pending: RenderNode? = null
    private var borrowed: RenderNode? = null
    private var committedBounds = Rect()
    private var committedMatrix = Matrix()
    private var pendingBounds = Rect()
    private var pendingMatrix = Matrix()
    private var recording = false
    private var capturing = false
    private var captured: RenderNode? = null

    fun capture(paint: () -> Boolean): RenderNode? {
        check(!capturing && !isActive)
        capturing = true
        return try {
            if (paint()) captured else null
        } finally {
            captured = null
            capturing = false
            discard()
        }
    }

    val isActive: Boolean get() = pending != null

    @Suppress("DEPRECATION")
    fun begin(host: Canvas, bounds: Rect, matrix: Matrix, unchanged: Boolean, recordingClip: Rect? = null): Canvas {
        check(!isActive)
        val node = RenderNode("Markline text transaction")
        pending = node
        pendingBounds = Rect(bounds)
        pendingMatrix = Matrix(matrix)
        // Window stop/trim can discard a retained node's display list without changing content.
        borrowed = if (!capturing && unchanged && committed?.hasDisplayList() == true && bounds == committedBounds && matrix == committedMatrix) committed else null
        node.setPosition(bounds.left, bounds.top, bounds.right, bounds.bottom)
        val staging = node.beginRecording(bounds.width(), bounds.height())
        recording = true
        val localMatrix = Matrix(matrix)
        localMatrix.postTranslate(-bounds.left.toFloat(), -bounds.top.toFloat())
        staging.setMatrix(localMatrix)
        staging.clipRect(recordingClip ?: host.clipBounds)
        if (borrowed != null) staging.clipRect(0, 0, 0, 0)
        // Changed content is re-recorded in full for the visible viewport; there
        // is no display-list chain retaining previous streaming revisions.
        return staging
    }

    @Suppress("DEPRECATION")
    fun commit(host: Canvas) {
        val node = checkNotNull(pending)
        check(host.isHardwareAccelerated)
        node.endRecording()
        recording = false
        if (capturing) {
            captured = node
            pending = null
            return
        }
        val output = borrowed ?: node
        val checkpoint = host.save()
        try {
            host.setMatrix(Matrix())
            host.drawRenderNode(output)
        } finally {
            host.restoreToCount(checkpoint)
        }
        committed = output
        committedBounds = pendingBounds
        committedMatrix = pendingMatrix
        if (borrowed != null) node.discardDisplayList()
        pending = null
        borrowed = null
    }

    fun discard() {
        val node = pending ?: return
        if (recording) node.endRecording()
        recording = false
        node.discardDisplayList()
        pending = null
        borrowed = null
    }

    fun releaseCommitted() {
        // HWUI may still consume a submitted node; release our ownership rather
        // than mutating that node's display list. An active borrow keeps it alive.
        committed = null
    }
}
