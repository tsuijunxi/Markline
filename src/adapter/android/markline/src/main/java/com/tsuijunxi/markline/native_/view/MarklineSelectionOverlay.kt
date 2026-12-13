//
//  MarklineSelectionOverlay.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.view

import com.tsuijunxi.markline.api.MarklineSelectionRect
import com.tsuijunxi.markline.api.MarklineSelectionSnapshot

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.view.View
import com.tsuijunxi.markline.native_.utils.screenDensity
import kotlin.math.hypot

internal enum class MarklineSelectionHandle { START, END }

internal class MarklineSelectionOverlay(context: Context, private val projectRect: (MarklineSelectionRect, Boolean) -> RectF?) : View(context) {
    private val highlightPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.argb(76, 53, 114, 174) }
    private val handlePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(53, 114, 174) }
    private val caretPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.argb(204, 53, 114, 174) }
    private var snapshot: MarklineSelectionSnapshot? = null
    private var startCaret: RectF? = null
    private var endCaret: RectF? = null
    private val handleRadius = 4f * screenDensity
    private val handleHitRadius = 24f * screenDensity

    val hasSelection: Boolean get() = snapshot != null
    val selectedText: String get() = snapshot?.selectedText.orEmpty()
    val currentSnapshot: MarklineSelectionSnapshot? get() = snapshot

    init {
        isClickable = false
        isFocusable = false
        setWillNotDraw(false)
    }

    fun bind(snapshot: MarklineSelectionSnapshot?) {
        this.snapshot = snapshot
        refreshProjection()
    }

    fun refreshProjection() {
        val value = snapshot
        startCaret = value?.let { projectRect(it.startPosition.caretRect, true) }
        endCaret = value?.let { projectRect(it.endPosition.caretRect, true) }
        invalidate()
    }

    fun handleAt(x: Float, y: Float): MarklineSelectionHandle? {
        val start = startCaret
        val end = endCaret
        val startDistance = start?.let { hypot(x - it.centerX(), y - it.top) } ?: Float.MAX_VALUE
        val endDistance = end?.let { hypot(x - it.centerX(), y - it.bottom) } ?: Float.MAX_VALUE
        if (startDistance > handleHitRadius && endDistance > handleHitRadius) return null
        return if (startDistance <= endDistance) MarklineSelectionHandle.START else MarklineSelectionHandle.END
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val value = snapshot ?: return
        value.fragments.forEach { fragment -> projectRect(fragment, false)?.let { canvas.drawRect(it, highlightPaint) } }
        startCaret?.let { caret ->
            canvas.drawRect(caret.centerX() - screenDensity, caret.top, caret.centerX() + screenDensity, caret.bottom, caretPaint)
            canvas.drawCircle(caret.centerX(), caret.top - handleRadius, handleRadius, handlePaint)
        }
        endCaret?.let { caret ->
            canvas.drawRect(caret.centerX() - screenDensity, caret.top, caret.centerX() + screenDensity, caret.bottom, caretPaint)
            canvas.drawCircle(caret.centerX(), caret.bottom + handleRadius, handleRadius, handlePaint)
        }
    }
}
