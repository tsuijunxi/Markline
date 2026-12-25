//
//  MarklinePlaybackView.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.BuildConfig
import com.tsuijunxi.markline.native_.diagnostics.SamplePaintDiagnostics

import com.tsuijunxi.markline.native_.runtime.MarklinePlaybackFrame
import com.tsuijunxi.markline.native_.runtime.PlaybackTextFade
import com.tsuijunxi.markline.native_.runtime.PlaybackBuildBudget

import android.animation.ValueAnimator
import android.content.Context
import android.graphics.Canvas
import android.graphics.Path
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Rect
import android.os.Build
import android.os.Looper
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.Choreographer
import android.view.View
import android.view.ViewTreeObserver
import android.view.accessibility.AccessibilityEvent
import android.widget.FrameLayout
import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.utils.screenDensity
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.max
import kotlin.math.min

/** Optional main-thread playback of published documents, without additional parsing or layout. */
@Keep
class MarklinePlaybackView @JvmOverloads constructor(context: Context, attrs: AttributeSet? = null) : FrameLayout(context, attrs) {
    /** Main-thread presentation notifications. Scrolling and message state belong to the host. */
    interface Listener {
        fun onPresentationChanged(view: MarklinePlaybackView) {}
        fun onPlaybackComplete(view: MarklinePlaybackView) {}
    }
    var listener: Listener? = null
    /** Optional trailing dot only while available content is exhausted and input is unfinished. */
    var loadingIndicatorEnabled = false
        set(value) { requireMainThread(); if (field != value) { field = value; updatePresentation() } }
    /** null inherits the bound document foreground. */
    var loadingIndicatorColor: Int? = null
        set(value) { requireMainThread(); field = value; updateLoadingIndicator() }
    val loadingIndicatorVisible: Boolean get() = loadingIndicatorEnabled && playbackEnabled && !playbackPaused &&
        current != null && !sourceFinished && !isPlaying && pending == null
    /** Logical container coordinates, null if the dot is clipped by a native block. */
    val loadingIndicatorRect: RectF? get() {
        if (!loadingIndicatorVisible) return null
        val caret = frame.trailingCaret
        val diameter = 6f
        val lineHeight = max(diameter, if (frame.hasTrailingCaret && caret.size >= 5) caret[3].toFloat() else 14f)
        val rtl = caret.size >= 5 && caret[4] != 0.0
        val availableWidth = if (width > 0) width / screenDensity else (current?.param?.logicalMaxWidth() ?: 0.0).toFloat()
        var x = if (frame.hasTrailingCaret && caret.size >= 5) caret[0].toFloat() else 0f
        var y = if (frame.hasTrailingCaret && caret.size >= 5) caret[1].toFloat() else 0f
        x += if (rtl) -10f else 4f
        if (frame.trailingBlockContainerId.isEmpty() && (x < 0 || x + diameter > availableWidth)) {
            x = if (rtl) max(0f, availableWidth - diameter) else 0f
            y += lineHeight
        }
        val rect = RectF(x, y + (lineHeight - diameter) / 2, x + diameter, y + (lineHeight + diameter) / 2)
        return if (frame.trailingBlockContainerId.isEmpty()) rect else contentView.playbackOverlayRect(rect, frame.trailingBlockContainerId)
    }
    private val loadingPaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val loadingView = object : View(context) {
        override fun onDraw(canvas: Canvas) { canvas.drawCircle(width / 2f, height / 2f, min(width, height) / 2f, loadingPaint) }
    }.apply { importantForAccessibility = IMPORTANT_FOR_ACCESSIBILITY_NO; isClickable = false }
    private var loadingAnimator: ValueAnimator? = null
    private var notifiedLoading = false
    private var notifiedLoadingRect: RectF? = null

    /** Inner main-thread document host. Bind documents through this container to keep playback state consistent. */
    val contentView = MarklineView(context)
    private val choreographer = Choreographer.getInstance()
    private var current: MarklineDocument? = null
    private var currentOwned = false
    private var pending: MarklineStreamUpdate? = null
    private var frame = MarklinePlaybackFrame()
    private val remainingPlaybackBudget = DoubleArray(1)
    private val textFade = PlaybackTextFade()
    private var notifiedFading = false
    /** Optional glyph-only fade; images and custom regions keep their existing appearance. */
    var textFadeEnabled = false
        set(value) {
            requireMainThread(); if (field == value) return
            field = value
            if (!value) textFade.reset(frame.sourceEnd)
            updatePresentation()
        }
    var textFadeDuration = 0.3
        set(value) { requireMainThread(); if (value.isFinite() && value > 0) { field = value; updatePresentation() } }
    val isFading: Boolean get() = textFadeEnabled && textFade.active
    private var lastRevision = 0L
    private var sourceFinished = false
    private var scheduled = false
    private var lastTick = 0L
    private var ready = false
    private var lastBuildDemand: Boolean? = null
    private var notifiedHeight = Float.NaN
    private var notifiedPlaying = false
    private var completionNotified = false
    private var paintedRowTop = 0f
    private var minimumPlaybackHeight = 0f
    private val revealPath = Path()
    private val viewportRect = Rect()
    private val scrollListener = ViewTreeObserver.OnScrollChangedListener { updateClock() }
    private val tick = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            scheduled = false
            val elapsed = if (lastTick > 0L) (frameTimeNanos - lastTick) / 1e9 else 1.0 / (display?.refreshRate ?: 60f)
            lastTick = frameTimeNanos
            advancePlayback(elapsed)
        }
    }
    /** Enables progressive reveal; defaults to false. Turning it off reveals all accepted content. */
    var playbackEnabled = false
        set(value) {
            requireMainThread()
            if (field == value) return
            field = value
            minimumPlaybackHeight = 0f
            contentView.cancelSelection()
            contentView.clearSearchHighlights()
            if (!value) showAll() else {
                frame = current?.playbackFrame(0.0, includeText = false) ?: MarklinePlaybackFrame()
                updatePresentation()
            }
        }
    /** Pauses the reveal clock only; input and document construction may continue. */
    var playbackPaused = false
        set(value) { requireMainThread(); field = value; updatePresentation() }
    /** Weighted units per second, default 60. Text/grapheme clusters cost 1, attachments 4; hidden block units do not consume time. */
    var playbackRate = 60.0
        set(value) { requireMainThread(); field = if (value.isFinite() && value > 0) min(value, 10000.0) else 60.0; updateBuildDemand() }
    /** True while current content is not fully revealed, including while paused. */
    val isPlaying: Boolean get() = current != null && !frame.complete
    /** True after the accepted final revision, pending document and text fades have completed. */
    val isPlaybackComplete: Boolean get() = sourceFinished && !isPlaying && pending == null && !isFading
    /** Revealed height in logical document units (dp), not physical View pixels. */
    private val bodyDisplayHeight: Float get() = if (playbackEnabled && !frame.complete) max(frame.height, minimumPlaybackHeight) else (current?.getHeight() ?: 0).toFloat()
    val displayHeight: Float get() = max(bodyDisplayHeight, loadingIndicatorRect?.bottom ?: 0f)
    /** Main-thread callback with playing state and current revealed height in logical units. */
    var playbackChangeHandler: ((Boolean, Float) -> Unit)? = null
    /** Optional PLAYBACK_BUFFERED feedback, emitted on changes and immediately on assignment.
     * Connect to stream.setBuildDemand; false also covers pause/offscreen. Lead time follows observed preparation/mount latency plus a safety margin. */
    var buildDemandHandler: ((Boolean) -> Unit)? = null
        set(value) { requireMainThread(); field = value; lastBuildDemand = null; updateBuildDemand() }
    private var buildBudget = PlaybackBuildBudget()
    internal var sampleRefillLeadSeconds: Double? = null
    private fun updateBuildDemand() {
        if (buildDemandHandler == null) return
        val visible = viewportRect
        val active = !playbackPaused && isAttachedToWindow && isShown && windowVisibility == VISIBLE && (height == 0 || getGlobalVisibleRect(visible))
        val leadSeconds = if (BuildConfig.DEBUG) sampleRefillLeadSeconds ?: buildBudget.leadSeconds else buildBudget.leadSeconds
        val needed = !playbackEnabled || (active && pending == null &&
            (current?.advancePlaybackProgress(frame.progress, playbackRate * leadSeconds, contentView.playbackScrollOverrides()) ?: frame.total) >= frame.total)
        reportBuildDemand(needed)
    }
    private fun reportBuildDemand(needed: Boolean) {
        val handler = buildDemandHandler ?: return
        if (lastBuildDemand == needed) return
        lastBuildDemand = needed
        handler(needed)
    }
    /** Main-thread callback once the accepted final revision is revealed and its text fades have settled. */
    var playbackCompletionHandler: (() -> Unit)? = null

    init {
        clipChildren = true
        addView(contentView, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT))
        addView(loadingView, LayoutParams(0, 0))
        contentView.playbackGeometryDidChangeHandler = { updatePresentation() }
        contentView.documentBoundHandler = { rebuilt ->
            val previous = current
            if (previous != null && previous !== rebuilt) {
                val wasPlaying = isPlaying
                val source = frame.sourceEnd
                val visibleHeight = displayHeight
                val owned = currentOwned
                current = rebuilt
                currentOwned = false // The inner view owns its accepted relayout result.
                if (owned) previous.close()
                minimumPlaybackHeight = if (wasPlaying) min(visibleHeight, rebuilt.getHeight().toFloat()) else 0f
                frame = rebuilt.playbackFrame(if (playbackEnabled && wasPlaying) 0.0 else Double.POSITIVE_INFINITY,
                    if (wasPlaying) source else -1, false)
                updatePresentation()
            }
        }
        ready = true
    }

    private fun requireMainThread() = check(Looper.myLooper() == Looper.getMainLooper()) { "Playback operations require the main thread" }

    /** Takes ownership on main; replacement and release close an accepted document.
     * Rejected documents remain caller-owned. Use retain() to share prepared content. */
    fun adoptDocument(document: MarklineDocument): Boolean {
        if (Looper.myLooper() != Looper.getMainLooper() || document.getDocumentGeneration() == 0L) return false
        stopClock()
        discardPending(document)
        lastRevision = 0
        sourceFinished = true
        completionNotified = false
        installDocument(document)
        return true
    }

    /** Accepted stream documents transfer ownership to this container, including the latest pending result. */
    @JvmOverloads fun applyStreamUpdate(update: MarklineStreamUpdate, replacingContent: Boolean = false): Boolean {
        requireMainThread()
        val next = update.document ?: return false
        if (!update.published || next.getDocumentGeneration() == 0L || update.revision <= lastRevision) return false
        lastRevision = update.revision
        completionNotified = false
        sourceFinished = update.final
        val append = current?.let { next.isSourceAppendOf(it) } ?: false
        if (replacingContent || !append) buildBudget = PlaybackBuildBudget()
        if (next.streamBuildStartedAtNanos > 0L)
            buildBudget.observePreparation((System.nanoTime() - next.streamBuildStartedAtNanos) / 1e9)
        if (replacingContent || !append || current == null) {
            discardPending(next)
            installDocument(next)
        } else if (isPlaying && playbackEnabled) {
            discardPending(next)
            pending = update
        } else {
            val offset = frame.sourceEnd
            discardPending(next)
            installDocument(next, offset)
        }
        updateBuildDemand()
        return true
    }

    private fun installDocument(document: MarklineDocument, source: Int = -1) {
        val mountStartedAt = System.nanoTime()
        if (source < 0) textFade.reset()
        // Resume by source position instead of replaying rows from a newer publication.
        // Preserve completed-prefix spacing until the next revealed row reaches it.
        minimumPlaybackHeight = if (source >= 0 && current != null) min(displayHeight, document.getHeight().toFloat()) else 0f
        val previous = current
        val previousOwned = currentOwned
        current = document
        currentOwned = true
        contentView.summaryLineLimit = 0
        contentView.mountDocument(document)
        if (previous !== document && previousOwned) previous?.close()
        frame = document.playbackFrame(if (playbackEnabled) 0.0 else Double.POSITIVE_INFINITY, source, false)
        if (source == Int.MAX_VALUE) textFade.reset(frame.sourceEnd)
        updatePresentation()
        buildBudget.observeMount((System.nanoTime() - mountStartedAt) / 1e9)
        if (BuildConfig.DEBUG) SamplePaintDiagnostics.installed(this)
    }

    private fun discardPending(except: MarklineDocument? = null) {
        pending?.document?.let { if (it !== except && it !== current) it.close() }
        pending = null
    }

    internal fun advancePlayback(elapsed: Double) {
        requireMainThread()
        if (!playbackEnabled || playbackPaused || (!isPlaying && !isFading) || !elapsed.isFinite() || elapsed <= 0) { updateClock(); return }
        textFade.advance(elapsed)
        if (!isPlaying) { updatePresentation(); return }
        var budget = min(elapsed, 0.15) * playbackRate
        // Reuse the one-value output buffer; no extra allocation per tick.
        repeat(2) {
            val remaining = remainingPlaybackBudget.takeIf { pending != null }
            val progress = current?.advancePlaybackProgress(frame.progress, budget, contentView.playbackScrollOverrides(), remaining) ?: 0.0
            val unspent = remaining?.get(0) ?: 0.0
            if (progress < frame.nextProgress) { frame.progress = progress; if (isFading) updatePresentation() else updateClock(); return }
            frame = current?.playbackFrame(progress, includeText = false) ?: MarklinePlaybackFrame()
            val next = pending?.document
            if (!frame.complete || next == null) { updatePresentation(); return }
            val offset = frame.sourceEnd
            val revision = lastRevision
            pending = null
            installDocument(next, offset)
            if (unspent <= 0 || current !== next || lastRevision != revision || frame.sourceEnd < offset ||
                !playbackEnabled || playbackPaused || !isPlaying) return
            budget = unspent
        }
    }

    /** Reveals the latest accepted document immediately; parser state is unchanged. */
    fun showAll() {
        requireMainThread()
        stopClock()
        pending?.document?.let { pending = null; installDocument(it, Int.MAX_VALUE); return }
        frame = current?.playbackFrame(Double.POSITIVE_INFINITY, includeText = false) ?: MarklinePlaybackFrame()
        textFade.reset(frame.sourceEnd)
        updatePresentation()
    }

    override fun getContentDescription(): CharSequence? =
        if (playbackEnabled && (isPlaying || isFading)) current?.playbackFrame(frame.progress)?.text else null

    private fun updatePresentation() {
        // Reveal one ordered unit immediately; preserve pause and subsequent pacing.
        if (playbackEnabled && !playbackPaused && frame.progress == 0.0 && !frame.complete &&
            frame.nextProgress.isFinite() && frame.nextProgress > 0.0) {
            current?.let { document ->
                val progress = document.advancePlaybackProgress(0.0, frame.nextProgress, contentView.playbackScrollOverrides())
                frame = document.playbackFrame(progress, includeText = false)
                textFade.reset(frame.sourceEnd)
            }
        }
        val fade = textFadeEnabled && playbackEnabled && (Build.VERSION.SDK_INT < 26 || ValueAnimator.areAnimatorsEnabled())
        current?.let { document ->
            val visual = document.playbackFrame(frame.progress, includeText = false, visualSourceStart = if (fade) textFade.querySource else Int.MAX_VALUE)
            textFade.observe(visual, fade, textFadeDuration)
        }
        val revealing = playbackEnabled && (isPlaying || isFading)
        contentView.isEnabled = !revealing
        contentView.importantForAccessibility = if (revealing) IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS else IMPORTANT_FOR_ACCESSIBILITY_AUTO
        importantForAccessibility = if (revealing) IMPORTANT_FOR_ACCESSIBILITY_YES else IMPORTANT_FOR_ACCESSIBILITY_NO
        if (revealing) sendAccessibilityEvent(AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED)
        contentView.applyPlaybackFrame(if (revealing) frame else null)
        contentView.applyPlaybackTextFade(textFade)
        revealPath.reset()
        val clips = frame.chromeClips.takeIf { it.isNotEmpty() } ?: frame.clips
        for (i in clips.indices step 4) revealPath.addRect((clips[i] * screenDensity).toFloat(), (clips[i + 1] * screenDensity).toFloat(),
            ((clips[i] + clips[i + 2]) * screenDensity).toFloat(), ((clips[i + 1] + clips[i + 3]) * screenDensity).toFloat(), Path.Direction.CW)
        updateLoadingIndicator()
        val loadingRect = loadingIndicatorRect
        val loadingChanged = notifiedLoading != loadingIndicatorVisible || notifiedLoadingRect != loadingRect
        notifiedLoading = loadingIndicatorVisible; notifiedLoadingRect = loadingRect?.let { RectF(it) }
        val heightChanged = notifiedHeight.isNaN() || abs(notifiedHeight - displayHeight) > 0.01f
        val stateChanged = notifiedPlaying != isPlaying || notifiedFading != isFading
        contentView.invalidatePlaybackRegion(min(paintedRowTop, frame.rowTop), displayHeight)
        paintedRowTop = frame.rowTop
        if (heightChanged) requestLayout()
        invalidate()
        updateClock()
        if (heightChanged || stateChanged) {
            notifiedHeight = displayHeight
            notifiedPlaying = isPlaying; notifiedFading = isFading
            playbackChangeHandler?.invoke(isPlaying, displayHeight)
        }
        if (heightChanged || stateChanged || loadingChanged) listener?.onPresentationChanged(this)
        if (isPlaybackComplete && !completionNotified) {
            completionNotified = true
            playbackCompletionHandler?.invoke()
            listener?.onPlaybackComplete(this)
        }
    }

    private fun updateLoadingIndicator() {
        if (!ready) return
        val rect = loadingIndicatorRect
        val visible = viewportRect
        val active = rect != null && isAttachedToWindow && isShown && windowVisibility == VISIBLE && (height == 0 || getGlobalVisibleRect(visible))
        loadingView.visibility = if (active) VISIBLE else INVISIBLE
        if (rect != null) {
            loadingView.layout((rect.left * screenDensity).toInt(), (rect.top * screenDensity).toInt(),
                ceil(rect.right * screenDensity).toInt(), ceil(rect.bottom * screenDensity).toInt())
            loadingPaint.color = loadingIndicatorColor ?: current?.param?.foregroundColor ?: android.graphics.Color.BLACK
            loadingView.invalidate()
        }
        val animate = active && !playbackPaused && (Build.VERSION.SDK_INT < 26 || ValueAnimator.areAnimatorsEnabled())
        if (!animate) { loadingAnimator?.cancel(); loadingAnimator = null; loadingView.alpha = 1f }
        else if (loadingAnimator == null) {
            loadingAnimator = ValueAnimator.ofFloat(1f, 0.3f).apply {
                duration = 400; repeatMode = ValueAnimator.REVERSE; repeatCount = ValueAnimator.INFINITE
                addUpdateListener { loadingView.alpha = it.animatedValue as Float }
                start()
            }
        }
    }

    private fun stopClock() { choreographer.removeFrameCallback(tick); scheduled = false; lastTick = 0L }

    private fun updateClock() {
        if (!ready) return
        updateLoadingIndicator()
        updateBuildDemand()
        if ((isPlaying || isFading) && Build.VERSION.SDK_INT >= 26 && !ValueAnimator.areAnimatorsEnabled()) { showAll(); return }
        val visible = viewportRect
        val inViewport = height == 0 || getGlobalVisibleRect(visible)
        if (!playbackEnabled || (!isPlaying && !isFading) || playbackPaused || !isAttachedToWindow || !isShown || windowVisibility != VISIBLE || !inViewport) { stopClock(); return }
        if (scheduled) return
        scheduled = true
        choreographer.postFrameCallback(tick)
    }

    override fun dispatchDraw(canvas: Canvas) {
        // Hardware rendering can skip draw() for a backgroundless FrameLayout.
        val saved = canvas.save()
        if (playbackEnabled && isPlaying) canvas.clipPath(revealPath)
        super.dispatchDraw(canvas)
        canvas.restoreToCount(saved)
        if (loadingView.visibility == VISIBLE) super.drawChild(canvas, loadingView, drawingTime)
    }

    override fun drawChild(canvas: Canvas, child: View, drawingTime: Long): Boolean =
        if (child === loadingView) true else super.drawChild(canvas, child, drawingTime)

    override fun onInterceptTouchEvent(event: MotionEvent): Boolean = (playbackEnabled && (isPlaying || isFading)) || super.onInterceptTouchEvent(event)

    override fun onTouchEvent(event: MotionEvent): Boolean = (playbackEnabled && (isPlaying || isFading)) || super.onTouchEvent(event)

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        super.onMeasure(widthMeasureSpec, heightMeasureSpec)
        setMeasuredDimension(measuredWidth, resolveSize(ceil(displayHeight * screenDensity).toInt(), heightMeasureSpec))
    }

    override fun onLayout(changed: Boolean, left: Int, top: Int, right: Int, bottom: Int) {
        val logicalWidth = (right - left) / screenDensity
        if (isPlaying && logicalWidth > 0 && abs(logicalWidth - (current?.param?.logicalMaxWidth() ?: logicalWidth.toDouble())) > 0.5) showAll()
        contentView.layout(0, 0, right - left, ceil((current?.getHeight() ?: 0) * screenDensity).toInt())
        updateClock()
    }

    override fun onAttachedToWindow() { super.onAttachedToWindow(); viewTreeObserver.addOnScrollChangedListener(scrollListener); updateClock() }

    override fun onDetachedFromWindow() { loadingAnimator?.cancel(); loadingAnimator = null; stopClock(); if (viewTreeObserver.isAlive) viewTreeObserver.removeOnScrollChangedListener(scrollListener); super.onDetachedFromWindow(); reportBuildDemand(!playbackEnabled) }

    override fun onWindowVisibilityChanged(visibility: Int) { super.onWindowVisibilityChanged(visibility); if (ready) updateClock() }

    override fun onVisibilityChanged(changedView: View, visibility: Int) { super.onVisibilityChanged(changedView, visibility); if (ready) updateClock() }

    /** Stops playback and closes every adopted or accepted stream document. */
    fun release() {
        requireMainThread()
        loadingAnimator?.cancel(); loadingAnimator = null
        stopClock()
        discardPending()
        contentView.release()
        if (currentOwned) current?.close()
        current = null
        minimumPlaybackHeight = 0f
        currentOwned = false
        frame = MarklinePlaybackFrame()
        textFade.reset()
        sourceFinished = false
        lastRevision = 0
        updatePresentation()
    }
}
