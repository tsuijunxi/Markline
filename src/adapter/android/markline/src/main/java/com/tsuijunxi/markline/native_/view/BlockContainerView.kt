//
//  BlockContainerView.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.view

import com.tsuijunxi.markline.api.MarklineBlockContainerSpec
import com.tsuijunxi.markline.api.MarklineDocument

import android.content.Context
import android.os.Build
import com.tsuijunxi.markline.native_.graphic.GutterRecording
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Path
import com.tsuijunxi.markline.native_.runtime.MarklinePlaybackFrame
import com.tsuijunxi.markline.native_.runtime.BlockPaintLayer
import android.text.TextUtils
import android.util.TypedValue
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.view.ViewConfiguration
import android.widget.Button
import android.widget.FrameLayout
import android.widget.HorizontalScrollView
import android.widget.TextView
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.utils.screenDensity
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.max

internal class BlockContainerView(
    context: Context,
    private var document: MarklineDocument,
    var spec: MarklineBlockContainerSpec,
    private val onContentTap: (Float, Float) -> Unit,
    private val onViewportChanged: () -> Unit,
    private val onCodeCopy: ((String) -> Unit)? = null
) : FrameLayout(context) {
    val scrollView = object : HorizontalScrollView(context) {
        private val touchSlop = ViewConfiguration.get(context).scaledTouchSlop
        private var downX = 0f
        private var downY = 0f
        private var downGeneration = -1L
        override fun onTouchEvent(event: MotionEvent): Boolean {
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> { downX = event.x; downY = event.y; downGeneration = bindingGeneration }
                MotionEvent.ACTION_CANCEL -> downGeneration = -1L
                MotionEvent.ACTION_UP -> {
                    val current = downGeneration == bindingGeneration
                    downGeneration = -1L
                    if (current && abs(event.x - downX) <= touchSlop && abs(event.y - downY) <= touchSlop) {
                        onContentTap(spec.x + (scrollX + event.x.coerceAtLeast(spec.pinnedLeadingWidth * screenDensity)) / screenDensity,
                            spec.y + (scrollY + event.y.coerceAtLeast(spec.headerHeight * screenDensity)) / screenDensity)
                        performClick()
                    }
                }
            }
            return super.onTouchEvent(event)
        }
        override fun performClick(): Boolean { super.performClick(); return true }
        override fun onScrollChanged(left: Int, top: Int, oldLeft: Int, oldTop: Int) {
            super.onScrollChanged(left, top, oldLeft, oldTop)
            if (left != oldLeft || top != oldTop) { getChildAt(0)?.invalidate(); onViewportChanged() }
        }
    }
    val codeCopyButton: Button? get() = copyButton
    private var copyButton: Button? = null
    private var bindingGeneration = 0L

    fun canRebind(next: MarklineBlockContainerSpec, nextDocument: MarklineDocument): Boolean =
        spec.identifier == next.identifier && spec.kind == next.kind && spec.pinnedLeadingWidth == next.pinnedLeadingWidth &&
            spec.headerHeight == next.headerHeight && spec.showsCodeLanguage == next.showsCodeLanguage &&
            spec.showsCodeCopyButton == next.showsCodeCopyButton && spec.codeLanguage == next.codeLanguage &&
            document.param.layoutStyle == nextDocument.param.layoutStyle && document.param.foregroundColor == nextDocument.param.foregroundColor

    fun bind(nextDocument: MarklineDocument, next: MarklineBlockContainerSpec, playback: Boolean = false) {
        ++bindingGeneration
        document = nextDocument
        spec = next
        scrollView.isHorizontalScrollBarEnabled = spec.horizontallyScrollable
        scrollView.overScrollMode = if (spec.horizontallyScrollable) OVER_SCROLL_IF_CONTENT_SCROLLS else OVER_SCROLL_NEVER
        val contentWidth = pixels(max(spec.contentWidth, spec.viewportWidth))
        val contentHeight = pixels(if (spec.verticallyScrollable) max(spec.contentHeight, spec.viewportHeight) else spec.viewportHeight)
        (scrollView.getChildAt(0) as BlockContainerRenderView).bind(document, spec, contentWidth, contentHeight, playback)
        for (index in 0 until childCount) (getChildAt(index) as? BlockContainerRenderView)?.bind(document, spec, pixels(spec.pinnedLeadingWidth), contentHeight, playback)
        requestLayout()
        invalidate()
    }

    init {
        setBackgroundColor(Color.TRANSPARENT)
        scrollView.isFillViewport = false
        scrollView.isHorizontalScrollBarEnabled = spec.horizontallyScrollable
        scrollView.isVerticalScrollBarEnabled = false
        scrollView.overScrollMode = if (spec.horizontallyScrollable) OVER_SCROLL_IF_CONTENT_SCROLLS else OVER_SCROLL_NEVER
        addView(scrollView, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        val contentWidth = pixels(max(spec.contentWidth, spec.viewportWidth))
        val contentHeight = pixels(if (spec.verticallyScrollable) max(spec.contentHeight, spec.viewportHeight) else spec.viewportHeight)
        scrollView.addView(BlockContainerRenderView(context, document, spec, contentWidth, contentHeight), LayoutParams(contentWidth, contentHeight))
        if (spec.pinnedLeadingWidth > 0) {
            val pinned = BlockContainerRenderView(context, document, spec, pixels(spec.pinnedLeadingWidth), contentHeight, true)
            pinned.isEnabled = false
            addView(pinned, LayoutParams(pixels(spec.pinnedLeadingWidth), contentHeight))
        }
        if (spec.headerHeight > 0) {
            val header = FrameLayout(context)
            header.setBackgroundColor(document.param.layoutStyle?.codeBackgroundColor ?: 0xffdfe2e5.toInt())
            val height = pixels(spec.headerHeight)
            if (spec.showsCodeLanguage) {
                val label = TextView(context)
                label.text = spec.codeLanguage.ifEmpty { "text" }
                label.setTextSize(TypedValue.COMPLEX_UNIT_DIP, 12f)
                label.setTextColor(document.param.foregroundColor)
                label.gravity = Gravity.CENTER_VERTICAL
                label.maxLines = 1
                label.ellipsize = TextUtils.TruncateAt.END
                label.setPadding(pixels(8f), 0, 0, 0)
                val params = LayoutParams(LayoutParams.MATCH_PARENT, height)
                params.rightMargin = if (spec.showsCodeCopyButton) pixels(56f.coerceAtMost(spec.viewportWidth)) else 0
                header.addView(label, params)
            }
            if (spec.showsCodeCopyButton) {
                copyButton = Button(context).apply {
                    setTextColor(document.param.foregroundColor)
                    backgroundTintList = android.content.res.ColorStateList.valueOf(document.param.layoutStyle?.codeBackgroundColor ?: Color.TRANSPARENT)
                    setText(android.R.string.copy)
                    setTextSize(TypedValue.COMPLEX_UNIT_DIP, 12f)
                    minWidth = 0; minimumWidth = 0; minHeight = 0; minimumHeight = 0
                    setPadding(0, 0, 0, 0)
                    contentDescription = "Copy complete code"
                    setOnClickListener { onCodeCopy?.invoke(spec.identifier) }
                }
                header.addView(copyButton, LayoutParams(pixels(56f.coerceAtMost(spec.viewportWidth)), height, Gravity.RIGHT))
            }
            addView(header, LayoutParams(LayoutParams.MATCH_PARENT, height))
        }
        post { scrollView.scrollTo(ceil(spec.offsetX * screenDensity).toInt(), ceil(spec.offsetY * screenDensity).toInt()) }
    }

    fun applyTextOpacity(ranges: DoubleArray?) {
        (scrollView.getChildAt(0) as BlockContainerRenderView).applyTextOpacity(ranges)
        for (index in 0 until childCount) (getChildAt(index) as? BlockContainerRenderView)?.applyTextOpacity(ranges)
    }

    fun applyPlaybackFrame(frame: MarklinePlaybackFrame?) {
        val active = frame?.takeIf { it.activeBlockContainerId == spec.identifier }
        (scrollView.getChildAt(0) as BlockContainerRenderView).applyPlaybackFrame(active)
        for (index in 0 until childCount) (getChildAt(index) as? BlockContainerRenderView)?.applyPlaybackFrame(active)
    }

    private fun pixels(value: Float): Int = max(1, ceil(value * screenDensity).toInt())
}

// The wrapper records changing clips while the paint children retain their
// display lists. Advancing a glyph does not call JNI or rebuild the text bitmap.
private class BlockContainerRenderView(
    context: Context, private var document: MarklineDocument,
    private var spec: MarklineBlockContainerSpec,
    private var contentWidth: Int, private var contentHeight: Int,
    private val pinned: Boolean = false
) : FrameLayout(context) {
    private val body = BlockContainerPaintView(context, document, spec, contentWidth, contentHeight, pinned)
    private var reveal: ForegroundRevealView? = null
    init { addView(body, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT)) }

    fun bind(nextDocument: MarklineDocument, next: MarklineBlockContainerSpec, width: Int, height: Int, playback: Boolean) {
        if (!playback) applyPlaybackFrame(null)
        (reveal?.getChildAt(0) as? BlockContainerPaintView)?.bind(nextDocument, next, width, height)
        document = nextDocument
        spec = next
        if (contentWidth != width || contentHeight != height) {
            contentWidth = width
            contentHeight = height
            layoutParams = LayoutParams(width, height)
        }
        body.bind(nextDocument, next, width, height)
    }

    fun applyTextOpacity(ranges: DoubleArray?) {
        body.applyTextOpacity(ranges)
        (reveal?.getChildAt(0) as? BlockContainerPaintView)?.applyTextOpacity(ranges)
    }

    fun applyPlaybackFrame(frame: MarklinePlaybackFrame?) {
        if (frame == null) {
            if (reveal == null) return
            removeView(reveal)
            reveal = null
            body.paintLayer = BlockPaintLayer.Complete
            return
        }
        val foreground = reveal ?: ForegroundRevealView(context,
            BlockContainerPaintView(context, document, spec, contentWidth, contentHeight, pinned, BlockPaintLayer.Foreground)).also {
            reveal = it
            body.paintLayer = BlockPaintLayer.Background
            addView(it, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        }
        foreground.updateClips(frame.clips, spec.x, spec.y)
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        super.onMeasure(MeasureSpec.makeMeasureSpec(resolveSize(contentWidth, widthMeasureSpec), MeasureSpec.EXACTLY),
            MeasureSpec.makeMeasureSpec(resolveSize(contentHeight, heightMeasureSpec), MeasureSpec.EXACTLY))
    }
}

private class ForegroundRevealView(context: Context, body: View) : FrameLayout(context) {
    private val path = Path()
    init { addView(body, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT)) }
    fun updateClips(clips: DoubleArray, originX: Float, originY: Float) {
        path.reset()
        for (i in clips.indices step 4) path.addRect(
            ((clips[i] - originX) * screenDensity).toFloat(), ((clips[i + 1] - originY) * screenDensity).toFloat(),
            ((clips[i] + clips[i + 2] - originX) * screenDensity).toFloat(),
            ((clips[i + 1] + clips[i + 3] - originY) * screenDensity).toFloat(), Path.Direction.CW)
        invalidate()
    }
    override fun dispatchDraw(canvas: Canvas) {
        val saved = canvas.save()
        canvas.clipPath(path)
        super.dispatchDraw(canvas)
        canvas.restoreToCount(saved)
    }
}

private class BlockContainerPaintView(
    context: Context,
    private var document: MarklineDocument,
    private var spec: MarklineBlockContainerSpec,
    private var contentWidth: Int,
    private var contentHeight: Int,
    private val pinned: Boolean = false,
    initialPaintLayer: BlockPaintLayer = BlockPaintLayer.Complete
) : FrameLayout(context) {
    private val graphics = Graphics2D(context)
    private var gutter: GutterRecording? = null
    fun applyTextOpacity(ranges: DoubleArray?) {
        val previous = graphics.playbackTextOpacity
        if (previous == null && ranges == null) return
        if (previous != null && ranges != null && previous.contentEquals(ranges)) return
        gutter = null
        graphics.playbackTextOpacity = ranges
        graphics.invalidateTextRender(null)
        invalidate()
    }

    var paintLayer: BlockPaintLayer = initialPaintLayer
        set(value) {
            if (field == value) return
            field = value
            // A layer switch changes commands even when document, viewport and
            // damage are unchanged. Do not reuse a background-only display list
            // as complete content (or retain complete text behind a reveal mask).
            graphics.invalidateTextRender(null)
            invalidate()
        }

    fun bind(nextDocument: MarklineDocument, next: MarklineBlockContainerSpec, width: Int, height: Int) {
        // Never skip document rebinding: hit tests and copy use the new source.
        // Reuse only a complete unchanged layer with identical viewport geometry.
        val resized = contentWidth != width || contentHeight != height
        val reuse = !resized && paintLayer == BlockPaintLayer.Complete &&
            graphics.playbackTextOpacity == null && spec == next &&
            nextDocument.canReuseBlockPaint(document, next.index, pinned)
        if (Build.VERSION.SDK_INT >= 29 && pinned && paintLayer == BlockPaintLayer.Foreground &&
            isHardwareAccelerated && graphics.playbackTextOpacity == null) {
            val pages = nextDocument.gutterPages(document, next.index)
            gutter = if (pages == null) null else (gutter ?: GutterRecording()).apply { bind(pages) }
        } else {
            gutter = null
        }
        document = nextDocument
        spec = next
        if (resized) {
            contentWidth = width
            contentHeight = height
            layoutParams = FrameLayout.LayoutParams(width, height)
        }
        if (!reuse) {
            graphics.invalidateTextRender(null)
            invalidate()
        }
    }

    init {
        setBackgroundColor(Color.TRANSPARENT)
        isClickable = false
        setWillNotDraw(false)
        graphics.setRootView(this)
        graphics.setTextLayoutWidthFromRootView(true)
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        // Keep the C++ layout size while measuring mounted native attachments.
        val width = resolveSize(contentWidth, widthMeasureSpec)
        val height = resolveSize(contentHeight, heightMeasureSpec)
        super.onMeasure(MeasureSpec.makeMeasureSpec(width, MeasureSpec.EXACTLY),
            MeasureSpec.makeMeasureSpec(height, MeasureSpec.EXACTLY))
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        graphics.beginViewMountTransaction()
        canvas.save()
        if (!graphics.clipToVisibleViewport(canvas)) { canvas.restore(); return }
        graphics.setCanvas(canvas)
        canvas.scale(screenDensity, screenDensity)
        if (!pinned) {
            val offset = generateSequence(parent) { it.parent }.filterIsInstance<HorizontalScrollView>().firstOrNull()?.scrollX?.div(screenDensity) ?: 0f
            val left = offset + spec.pinnedLeadingWidth
            var right = contentWidth / screenDensity
            if (paintLayer == BlockPaintLayer.Foreground && spec.pinnedLeadingWidth > 0 &&
                (Build.VERSION.SDK_INT < 29 || !canvas.isHardwareAccelerated)) {
                val inkRight = document.foregroundRight(spec.index)
                if (inkRight > left) right = minOf(right, inkRight)
            }
            canvas.clipRect(left, spec.headerHeight, right, contentHeight / screenDensity)
        }
        val recorded = if (Build.VERSION.SDK_INT >= 29 && canvas.isHardwareAccelerated) {
            gutter?.draw(canvas, graphics, document, spec.index) == true
        } else false
        val publishable = recorded || document.paintBlockContainer(spec.index, graphics, pinned, paintLayer)
        canvas.restore()
        graphics.finishViewMountTransaction(publishable)
    }

    override fun onDetachedFromWindow() {
        gutter = null
        graphics.releaseCommittedTextBitmap()
        super.onDetachedFromWindow()
    }
}
