//
//  Graphics2D.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Bitmap
import android.graphics.Paint
import android.graphics.Matrix
import android.graphics.Rect
import android.graphics.RectF
import android.graphics.PorterDuff
import android.graphics.Paint.Style
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.text.TextPaint
import android.text.SpannableString
import android.text.Spanned
import android.text.StaticLayout
import android.text.Layout
import android.text.style.ForegroundColorSpan
import android.view.View
import android.view.ViewGroup
import android.view.ViewTreeObserver
import android.widget.FrameLayout
import androidx.annotation.Keep
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineView
import com.tsuijunxi.markline.native_.utils.IView
import com.tsuijunxi.markline.native_.plugin.DeferredCustomElementView
import com.tsuijunxi.markline.native_.plugin.CustomImageView
import com.tsuijunxi.markline.native_.utils.RetryImageLayout
import com.tsuijunxi.markline.native_.utils.screenDensity
import java.lang.ref.WeakReference
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.max

/** Bitmap buffer limits for software and pre-Android 10 rendering. Hardware recording uses no viewport bitmap. */
@Keep
data class AndroidTextRenderMemoryPolicy(
    val maxBytes: Long = AndroidTextRenderBitmapPool.DEFAULT_MAX_BYTES,
    val maxEntries: Int = AndroidTextRenderBitmapPool.DEFAULT_MAX_ENTRIES
)

@Keep
class Graphics2D @JvmOverloads constructor(
    private val context: Context,
    canvas: Canvas? = null,
    private val textTransactionBackend: AndroidTextRenderTransactionBackend = AndroidDefaultTextRenderTransactionBackend
) {
    // Packed sourceStart/sourceEnd/alpha triples. Null keeps normal drawing allocation-free.
    @JvmField var playbackTextOpacity: DoubleArray? = null
    private val paint = TextPaint(Paint.ANTI_ALIAS_FLAG)
    private var canvas: WeakReference<Canvas>? = null
    private var renderNodeTransaction: AndroidTextRenderNodeTransaction? = null
    private var textTransactionBitmap: Bitmap? = null
    private var textTransactionCanvas: Canvas? = null
    private var textTransactionPool: AndroidTextRenderBitmapPool? = null
    private var textLayoutWidthFromRootView = false
    private var committedTextBitmap: Bitmap? = null
    private var committedTextPool: AndroidTextRenderBitmapPool? = null
    private var textTransactionBounds = Rect()
    private var textTransactionMatrix = Matrix()
    private var committedTextBounds = Rect()
    private var committedTextMatrix = Matrix()
    private var pendingTextDamage: RectF? = null
    private var incrementalTextRendering = false
    // Only the hardware playback body can reuse its recording while scrolling.
    // The playback parent still clips all not-yet-revealed pixels.
    private var retainedViewport: Rect? = null
    internal fun retainPlaybackViewport(enabled: Boolean) {
        if (!enabled) retainedViewport = null
        else if (retainedViewport == null) retainedViewport = Rect()
    }

    // In document pixels. A null window keeps standalone and offscreen rendering eager.
    private var formulaViewport: Rect? = null
    private var lastVisibleBounds = Rect()
    private fun updateVisibleBounds() {
        rootView?.get()?.let { root ->
            val visible = Rect()
            root.getLocalVisibleRect(visible)
            if (visible != lastVisibleBounds) {
                lastVisibleBounds = visible
                if (!root.isHardwareAccelerated || retainedViewport?.contains(visible) != true) root.invalidate()
            }
        }
    }
    private val scrollListener = ViewTreeObserver.OnScrollChangedListener { updateVisibleBounds() }
    private val preDrawListener = ViewTreeObserver.OnPreDrawListener {
        updateVisibleBounds()
        true
    }
    private val windowFocusListener = ViewTreeObserver.OnWindowFocusChangeListener { hasFocus ->
        // Retained HWUI resources belong to the window lifecycle, not the document revision.
        if (hasFocus) {
            releaseCommittedTextBitmap()
            rootView?.get()?.invalidate()
        }
    }
    private val attachListener = object : View.OnAttachStateChangeListener {
        override fun onViewAttachedToWindow(view: View) {
            view.viewTreeObserver.addOnScrollChangedListener(scrollListener)
            view.viewTreeObserver.addOnPreDrawListener(preDrawListener)
            view.viewTreeObserver.addOnWindowFocusChangeListener(windowFocusListener)
            view.invalidate()
        }
        override fun onViewDetachedFromWindow(view: View) {
            if (view.viewTreeObserver.isAlive) view.viewTreeObserver.removeOnScrollChangedListener(scrollListener)
            if (view.viewTreeObserver.isAlive) view.viewTreeObserver.removeOnPreDrawListener(preDrawListener)
            if (view.viewTreeObserver.isAlive) view.viewTreeObserver.removeOnWindowFocusChangeListener(windowFocusListener)
        }
    }
    private var retainedGlyphFontResolver: AndroidRetainedGlyphCanvasBackend.FontResolver? = AndroidFontCatalogHost.fontResolver()
    private var rootView: WeakReference<FrameLayout>? = null
    private val mountedViews = linkedSetOf<View>()
    private val customViewOwners = linkedMapOf<View, DeferredCustomElementView>()

    internal fun ownsMountedCustomView(view: View): Boolean = view in customViewOwners

    private val pendingViews = linkedSetOf<View>()
    private data class ViewMount(val owner: IView, val view: View, val width: Int, val height: Int, val x: Float, val y: Float)
    private data class ViewState(val x: Float, val y: Float, val visibility: Int)
    private val pendingViewMounts = linkedMapOf<View, ViewMount>()
    private val mountedViewStates = linkedMapOf<View, ViewState>()
    private var mOldDrawPaintStyle: Style? = null

    private fun init() {
        paint.color = Color.BLACK
        paint.isAntiAlias = true
        paint.style = Style.STROKE
        paint.isSubpixelText = true
        paint.isLinearText = true
    }

    fun setRootView(rootView: FrameLayout) {
        if (this.rootView?.get() !== rootView) {
            this.rootView?.get()?.let { previous ->
                previous.removeOnAttachStateChangeListener(attachListener)
                if (previous.viewTreeObserver.isAlive) previous.viewTreeObserver.removeOnScrollChangedListener(scrollListener)
                if (previous.viewTreeObserver.isAlive) previous.viewTreeObserver.removeOnPreDrawListener(preDrawListener)
                if (previous.viewTreeObserver.isAlive) previous.viewTreeObserver.removeOnWindowFocusChangeListener(windowFocusListener)
            }
            mountedViews.forEach { RetryImageLayout.cancelRequestsIn(it); it.parent?.let { parent -> (parent as? ViewGroup)?.removeView(it) } }
            mountedViews.clear()
            customViewOwners.clear()
            pendingViews.clear()
            pendingViewMounts.clear()
            mountedViewStates.clear()
            releaseCommittedTextBitmap()
            rootView.addOnAttachStateChangeListener(attachListener)
            if (rootView.isAttachedToWindow) rootView.viewTreeObserver.addOnScrollChangedListener(scrollListener)
            if (rootView.isAttachedToWindow) rootView.viewTreeObserver.addOnPreDrawListener(preDrawListener)
            if (rootView.isAttachedToWindow) rootView.viewTreeObserver.addOnWindowFocusChangeListener(windowFocusListener)
        }
        this.rootView = WeakReference(rootView)
    }

    fun clipToVisibleViewport(canvas: Canvas): Boolean {
        val root = rootView?.get() ?: return true
        if (!root.isAttachedToWindow) return true
        val visible = Rect()
        val recording = retainedViewport?.takeIf { canvas.isHardwareAccelerated }
        recording?.setEmpty()
        if (!root.getLocalVisibleRect(visible)) return false
        lastVisibleBounds = visible
        // Use the entire recorded region, not the dirty clip. HWUI can reveal
        // its extra rows without invoking drawView again.
        if (root is MarklineView) formulaViewport = recording ?: visible
        if (recording == null) return canvas.clipRect(visible)
        // Extend only downward and never past the current document. This is
        // a display-list recording bound, not an additional bitmap or layer.
        recording.set(visible)
        recording.bottom = minOf(root.height, visible.bottom + visible.height() / 3)
        return canvas.clipRect(recording)
    }

    fun getRootView() : FrameLayout? {
        return rootView?.get()
    }

    fun setCanvas(canvas: Canvas) {
        this.canvas = WeakReference(canvas)
    }

    private var recordingClip: Rect? = null

    @android.annotation.TargetApi(29)
    internal fun recordGutterPage(document: MarklineDocument, index: Int, start: Int, count: Int, clip: Rect): android.graphics.RenderNode? {
        if (textTransactionBackend !== AndroidDefaultTextRenderTransactionBackend) return null
        val transaction = renderNodeTransaction ?: AndroidTextRenderNodeTransaction().also { renderNodeTransaction = it }
        return try {
            recordingClip = clip
            transaction.capture { document.paintGutterPage(index, this, start, count) }
        } finally {
            recordingClip = null
            // A slice is never an unchanged whole-layer transaction.
            invalidateTextRender(null)
        }
    }

    fun invalidateTextRender(damage: RectF? = null) {
        incrementalTextRendering = true
        if (damage == null) pendingTextDamage = null
        else pendingTextDamage?.union(damage)
    }

    @Keep
    fun getTextRenderClip(): DoubleArray {
        val clip = textTransactionCanvas?.clipBounds ?: Rect()
        return doubleArrayOf(clip.left.toDouble(), clip.top.toDouble(), clip.width().toDouble(), clip.height().toDouble())
    }

    fun setTextLayoutWidthFromRootView(enabled: Boolean) {
        textLayoutWidthFromRootView = enabled
    }

    private fun getCanvas(): Canvas? {
        return textTransactionCanvas ?: canvas?.get()
    }

    fun setRetainedGlyphFontResolver(resolver: AndroidRetainedGlyphCanvasBackend.FontResolver?) {
        retainedGlyphFontResolver = resolver
    }

    @Keep
    @Suppress("DEPRECATION")
    fun beginTextRenderTransaction(): Int {
        if (textTransactionCanvas != null) return TEXT_TRANSACTION_ALREADY_ACTIVE
        val host = canvas?.get() ?: return TEXT_TRANSACTION_CANVAS_UNAVAILABLE
        val deviceBounds = RectF(recordingClip ?: host.clipBounds)
        val matrix = host.matrix
        matrix.mapRect(deviceBounds)
        val bounds = Rect(floor(deviceBounds.left.toDouble()).toInt(), floor(deviceBounds.top.toDouble()).toInt(), ceil(deviceBounds.right.toDouble()).toInt(), ceil(deviceBounds.bottom.toDouble()).toInt())
        if (recordingClip == null && !bounds.intersect(0, 0, host.width, host.height)) return TEXT_TRANSACTION_INVALID_SIZE
        val transactionWidth = bounds.width()
        val transactionHeight = bounds.height()
        if (transactionWidth <= 0 || transactionHeight <= 0 || transactionWidth > MAX_TEXT_TRANSACTION_DIMENSION || transactionHeight > MAX_TEXT_TRANSACTION_DIMENSION) {
            return TEXT_TRANSACTION_INVALID_SIZE
        }
        return try {
            // Record commands on hardware windows instead of allocating a viewport
            // bitmap. Injected/software backends retain the bitmap transaction path.
            if (Build.VERSION.SDK_INT >= 29 && host.isHardwareAccelerated && textTransactionBackend === AndroidDefaultTextRenderTransactionBackend) {
                val transaction = renderNodeTransaction ?: AndroidTextRenderNodeTransaction().also { renderNodeTransaction = it }
                textTransactionCanvas = transaction.begin(host, bounds, matrix,
                    incrementalTextRendering && pendingTextDamage?.isEmpty == true, recordingClip)
                return TEXT_TRANSACTION_READY
            }
            val previous = committedTextBitmap
            val reusable = incrementalTextRendering && previous != null && committedTextBounds == bounds && committedTextMatrix == matrix && pendingTextDamage != null
            // An empty damage clip cannot mutate pixels. Keep the committed image
            // and run the normal validation/mount/commit path without a full copy.
            val unchanged = reusable && pendingTextDamage!!.isEmpty && committedTextPool === textRenderBitmapPool
            val pool = if (unchanged) committedTextPool ?: textRenderBitmapPool else textRenderBitmapPool
            val bitmap = if (unchanged) previous!! else {
                val acquired = textTransactionBackend.acquire(pool, transactionWidth, transactionHeight)
                if (acquired.status == AndroidTextRenderBitmapPool.STATUS_BUDGET_EXCEEDED) return TEXT_TRANSACTION_BUDGET_EXCEEDED
                if (acquired.status != AndroidTextRenderBitmapPool.STATUS_READY) return TEXT_TRANSACTION_ALLOCATION_FAILED
                acquired.bitmap ?: return TEXT_TRANSACTION_ALLOCATION_FAILED
            }
            val staging = Canvas(bitmap)
            textTransactionBitmap = bitmap
            textTransactionCanvas = staging
            textTransactionPool = pool
            textTransactionBounds = bounds
            textTransactionMatrix = Matrix(matrix)
            if (reusable && !unchanged) staging.drawBitmap(previous!!, 0f, 0f, null)
            val localMatrix = Matrix(matrix)
            localMatrix.postTranslate(-bounds.left.toFloat(), -bounds.top.toFloat())
            staging.setMatrix(localMatrix)
            staging.clipRect(host.clipBounds)
            if (reusable) {
                val damage = RectF(pendingTextDamage!!)
                if (!damage.isEmpty) damage.inset(-1f / screenDensity, -1f / screenDensity)
                staging.clipRect(damage)
            }
            staging.drawColor(Color.TRANSPARENT, PorterDuff.Mode.CLEAR)
            TEXT_TRANSACTION_READY
        } catch (_: RuntimeException) {
            discardTextRenderTransaction()
            TEXT_TRANSACTION_ALLOCATION_FAILED
        } catch (_: OutOfMemoryError) {
            discardTextRenderTransaction()
            TEXT_TRANSACTION_ALLOCATION_FAILED
        }
    }

    @Keep
    fun commitTextRenderTransaction(): Int {
        val host = canvas?.get() ?: run {
            discardTextRenderTransaction()
            return TEXT_TRANSACTION_CANVAS_UNAVAILABLE
        }
        if (Build.VERSION.SDK_INT >= 29 && renderNodeTransaction?.isActive == true) {
            return try {
                renderNodeTransaction!!.commit(host)
                textTransactionCanvas = null
                // A software-to-hardware switch no longer needs the old bitmap.
                val bitmap = committedTextBitmap
                committedTextBitmap = null
                committedTextPool?.release(bitmap)
                committedTextPool = null
                pendingTextDamage = RectF()
                TEXT_TRANSACTION_COMMITTED
            } catch (_: RuntimeException) {
                discardTextRenderTransaction()
                TEXT_TRANSACTION_COMMIT_FAILED
            }
        }
        val bitmap = textTransactionBitmap ?: return TEXT_TRANSACTION_NOT_ACTIVE
        val pool = textTransactionPool ?: textRenderBitmapPool
        return try {
            // The backend consumes the bitmap, never its staging canvas.
            detachTextBitmap()
            textTransactionBackend.commit(host, bitmap, textTransactionBounds.left, textTransactionBounds.top)
            if (Build.VERSION.SDK_INT >= 29) renderNodeTransaction?.releaseCommitted()
            textTransactionCanvas = null
            textTransactionBitmap = null
            textTransactionPool = null
            retainCommittedTextBitmap(bitmap, pool)
            committedTextBounds = Rect(textTransactionBounds)
            committedTextMatrix = Matrix(textTransactionMatrix)
            pendingTextDamage = RectF()
            TEXT_TRANSACTION_COMMITTED
        } catch (_: RuntimeException) {
            discardTextRenderTransaction()
            TEXT_TRANSACTION_COMMIT_FAILED
        }
    }

    private fun detachTextBitmap() {
        // A native Canvas can hold the pixel storage past Bitmap.recycle()
        // until its finalizer runs. Only detach our own software target.
        if (textTransactionBitmap != null) {
            textTransactionCanvas?.setBitmap(null)
            textTransactionCanvas = null
        }
    }

    @Keep
    fun discardTextRenderTransaction() {
        detachTextBitmap()
        if (Build.VERSION.SDK_INT >= 29) renderNodeTransaction?.discard()
        textTransactionCanvas = null
        if (textTransactionBitmap !== committedTextBitmap) {
            (textTransactionPool ?: textRenderBitmapPool).release(textTransactionBitmap)
        }
        textTransactionBitmap = null
        textTransactionPool = null
    }

    private fun retainCommittedTextBitmap(bitmap: Bitmap, pool: AndroidTextRenderBitmapPool) {
        val previousBitmap = committedTextBitmap
        val previousPool = committedTextPool
        if (previousBitmap === bitmap) return
        committedTextBitmap = bitmap
        committedTextPool = pool
        if (previousBitmap == null || previousPool == null) return
        val release = Runnable { previousPool.release(previousBitmap) }
        rootView?.get()?.postOnAnimation(release)
            ?: MainHandlerUtils.getMainHandler().post(release)
    }

    fun releaseCommittedTextBitmap() {
        if (Build.VERSION.SDK_INT >= 29) renderNodeTransaction?.releaseCommitted()
        val bitmap = committedTextBitmap
        val pool = committedTextPool
        committedTextBitmap = null
        committedTextPool = null
        pendingTextDamage = null
        // An unchanged transaction may borrow this bitmap until commit/discard.
        if (bitmap !== textTransactionBitmap) pool?.release(bitmap)
    }

    @Keep
    @JvmOverloads
    fun drawRetainedGlyphs(glyphIds: IntArray, positions: FloatArray, stableFontId: String, fontGeneration: Long, fontSize: Float, boldStrokeWidth: Float = 0f): Int {
        return AndroidRetainedGlyphCanvasBackend.draw(getCanvas(), paint, glyphIds, positions, stableFontId, fontGeneration, retainedGlyphFontResolver, fontSize, boldStrokeWidth)
    }

    private fun setFont(font: Font) {
        paint.typeface = font.getTypeface()
        paint.textSize = font.getSize()
        paint.textSkewX = if (font.isItalic) {
            -0.25F
        } else {
            0.0F
        }
    }

    @Keep
    fun setColor(c: Int) {
        paint.color = c
    }

    fun getColor(): Int {
        return paint.color
    }

    private fun saveDrawPaintStyle() {
        mOldDrawPaintStyle = paint.style
    }

    private fun restoreDrawPaintStyle() {
        paint.style = mOldDrawPaintStyle
    }

    private fun setDrawPaintFillStyle() {
        paint.style = Style.FILL
    }

    private fun beforeFill() {
        saveDrawPaintStyle()
        setDrawPaintFillStyle()
    }

    private fun afterFill() {
        restoreDrawPaintStyle()
    }

    /** Draws one code line with native text measurement and per-range colors. */
    fun drawStyledText(text: String?, x: Float, baseline: Float,
                       starts: IntArray, ends: IntArray, colors: IntArray,
                       clipped: Boolean, clipX: Float, clipY: Float,
                       clipWidth: Float, clipHeight: Float) {
        val canvas = getCanvas() ?: return
        text ?: return
        if (text.isEmpty()) return
        val styled = SpannableString(text)
        val count = minOf(starts.size, ends.size, colors.size)
        for (index in 0 until count) {
            val start = starts[index].coerceIn(0, styled.length)
            val end = ends[index].coerceIn(start, styled.length)
            if (end > start) {
                styled.setSpan(ForegroundColorSpan(colors[index]), start, end, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
            }
        }
        val width = maxOf(1, kotlin.math.ceil(paint.measureText(text).toDouble()).toInt() + 1)
        val layout = StaticLayout(styled, paint, width, Layout.Alignment.ALIGN_NORMAL, 1.0f, 0.0f, false)
        val previousStyle = paint.style
        paint.style = Style.FILL
        canvas.save()
        if (clipped) canvas.clipRect(clipX, clipY, clipX + clipWidth, clipY + clipHeight)
        canvas.translate(x, baseline - layout.getLineBaseline(0))
        layout.draw(canvas)
        canvas.restore()
        paint.style = previousStyle
    }

    private fun drawText(txt: String?, x: Float, y: Float) {
        val canvas = getCanvas() ?: return
        txt ?: return
        beforeFill()
        canvas.drawText(txt,  0, txt.length, x, y, paint)
        afterFill()
    }

    private fun drawRect(x: Float, y: Float, w: Float, h: Float) {
        val canvas = getCanvas() ?: return
        canvas.drawRect(x, y, (x + w), (y + h), paint)
    }

    private fun fillRect(x: Float, y: Float, w: Float, h: Float) {
        beforeFill()
        drawRect(x, y, w, h)
        afterFill()
    }


    private fun fillRoundRect(x: Float, y: Float, w: Float, h: Float, rx: Float, ry: Float) {
        val canvas = getCanvas() ?: return
        beforeFill()
        canvas.drawRoundRect(x, y, x + w, y + h, rx, ry, paint)
        afterFill()
    }

    @Keep
    @JvmOverloads
    fun drawGlyphPathCommands(verbs: IntArray, points: FloatArray, boldStrokeWidth: Float = 0f): Int {
        val target = getCanvas() ?: return GLYPH_PATH_CANVAS_UNAVAILABLE
        if (verbs.isEmpty() || verbs.size > MAX_GLYPH_PATH_VERBS || points.size > MAX_GLYPH_PATH_POINTS) return GLYPH_PATH_INVALID_COMMANDS
        if (!boldStrokeWidth.isFinite() || boldStrokeWidth < 0f) return GLYPH_PATH_INVALID_COMMANDS
        val path = android.graphics.Path()
        path.fillType = android.graphics.Path.FillType.WINDING
        var point = 0
        try {
            verbs.forEach { verb ->
                when (verb) {
                    GLYPH_PATH_MOVE -> { if (point + 2 > points.size) return GLYPH_PATH_INVALID_COMMANDS; path.moveTo(points[point], points[point + 1]); point += 2 }
                    GLYPH_PATH_LINE -> { if (point + 2 > points.size) return GLYPH_PATH_INVALID_COMMANDS; path.lineTo(points[point], points[point + 1]); point += 2 }
                    GLYPH_PATH_QUAD -> { if (point + 4 > points.size) return GLYPH_PATH_INVALID_COMMANDS; path.quadTo(points[point], points[point + 1], points[point + 2], points[point + 3]); point += 4 }
                    GLYPH_PATH_CUBIC -> { if (point + 6 > points.size) return GLYPH_PATH_INVALID_COMMANDS; path.cubicTo(points[point], points[point + 1], points[point + 2], points[point + 3], points[point + 4], points[point + 5]); point += 6 }
                    GLYPH_PATH_CLOSE -> path.close()
                    else -> return GLYPH_PATH_INVALID_COMMANDS
                }
            }
            if (point != points.size) return GLYPH_PATH_INVALID_COMMANDS
            beforeFill()
            val previousStrokeWidth = paint.strokeWidth
            val previousStrokeJoin = paint.strokeJoin
            paint.style = if (boldStrokeWidth > 0f) Paint.Style.FILL_AND_STROKE else Paint.Style.FILL
            paint.strokeWidth = boldStrokeWidth
            paint.strokeJoin = Paint.Join.ROUND
            return try {
                target.drawPath(path, paint)
                GLYPH_PATH_DRAWN
            } finally {
                paint.strokeWidth = previousStrokeWidth
                paint.strokeJoin = previousStrokeJoin
                afterFill()
            }
        } catch (_: RuntimeException) {
            return GLYPH_PATH_INVOCATION_FAILED
        }
    }

    fun record(action: Int, arg: Any?, args: FloatArray?) {
        when (action) {
            ACTION_SET_FONT -> (arg as? Font)?.let(::setFont)
            ACTION_DRAW_TEXT -> finiteArgs(args, 2)?.let { drawText(arg as? String, it[0], it[1]) }
            ACTION_FILL_RECT -> finiteArgs(args, 4)?.let { fillRect(it[0], it[1], it[2], it[3]) }
            ACTION_FILL_ROUND_RECT -> finiteArgs(args, 6)?.let {
                fillRoundRect(it[0], it[1], it[2], it[3], it[4], it[5])
            }
            ACTION_DRAW_VIEW -> {
                if (args == null) drawView(arg as? IView)
                else finiteArgs(args, 2)?.let { drawView(arg as? IView, it[0].toDouble(), it[1].toDouble()) }
            }
            ACTION_DRAW_BITMAP -> finiteArgs(args, 4)?.let { bounds ->
                val bitmap = arg as? Bitmap ?: return@let
                getCanvas()?.drawBitmap(bitmap, null, RectF(bounds[0], bounds[1], bounds[0] + bounds[2], bounds[1] + bounds[3]), null)
            }
        }
    }

    private fun finiteArgs(args: FloatArray?, requiredCount: Int): FloatArray? {
        val values = args ?: return null
        if (values.size < requiredCount) return null
        for (index in 0 until requiredCount) if (!values[index].isFinite()) return null
        return values
    }

    private fun drawView(view: IView?, layoutWidth: Double? = null, layoutHeight: Double? = null) {
        val host = rootView?.get() ?: return
        val platformView = view ?: return
        val viewport = formulaViewport
        if (viewport != null && platformView is DeferredCustomElementView && platformView.isViewportFormula) {
            val margin = 64f * screenDensity
            val top = platformView.topPx
            val extent = layoutHeight ?: (platformView.getViewHeight() + platformView.getViewDepth())
            if (top >= viewport.bottom + margin || top + extent * screenDensity <= viewport.top - margin) return
        }
        val reusableImage = if (platformView is CustomImageView) mountedViews.filterIsInstance<RetryImageLayout>().firstOrNull {
            it.parent === host && it !in pendingViews && platformView.matches(it)
        } else null
        val reusableCustom = if (platformView is DeferredCustomElementView) customViewOwners.entries.firstOrNull {
            it.key.parent === host && it.key !in pendingViews && platformView.matches(it.value)
        }?.key else null
        if (reusableCustom != null) (platformView as DeferredCustomElementView).positionAndroidView(reusableCustom)
        val nativeView = reusableImage ?: reusableCustom ?: platformView.getAndroidView(context)
        if (reusableImage != null) (platformView as CustomImageView).positionAndroidView(reusableImage)
        val width = max(1, ceil((layoutWidth ?: platformView.getViewWidth()) * screenDensity).toInt())
        val height = max(1, ceil((layoutHeight ?: (max(0.0, platformView.getViewHeight()) + max(0.0, platformView.getViewDepth()))) * screenDensity).toInt())
        pendingViews.add(nativeView)
        pendingViewMounts[nativeView] = ViewMount(platformView, nativeView, width, height, nativeView.translationX, nativeView.translationY)
    }

    /** Release native attachments and their callback owners when the host is recycled. */
    internal fun clearMountedViews() {
        beginViewMountTransaction()
        finishViewMountTransaction(true)
    }

    fun beginViewMountTransaction() {
        formulaViewport = null
        pendingViews.clear()
        pendingViewMounts.clear()
        mountedViewStates.clear()
        mountedViews.forEach { mountedViewStates[it] = ViewState(it.translationX, it.translationY, it.visibility) }
    }

    fun finishViewMountTransaction(publishable: Boolean) {
        if (!publishable) {
            // Source objects may have updated positions while recording draw commands.
            mountedViewStates.forEach { (view, state) ->
                view.translationX = state.x
                view.translationY = state.y
                view.visibility = state.visibility
            }
            pendingViews.filter { it !in mountedViews && it.parent == null }.forEach { RetryImageLayout.cancelRequestsIn(it) }
            pendingViews.clear()
            pendingViewMounts.clear()
            mountedViewStates.clear()
            return
        }
        val host = rootView?.get() ?: run {
            finishViewMountTransaction(false)
            return
        }
        mountedViews.filterNot { pendingViews.contains(it) }
            .forEach { view -> RetryImageLayout.cancelRequestsIn(view); (view.parent as? ViewGroup)?.removeView(view) }
        pendingViewMounts.values.forEach { mount ->
            val view = mount.view
            val parent = view.parent as? ViewGroup
            if (parent !== host) {
                parent?.removeView(view)
                host.addView(view, FrameLayout.LayoutParams(mount.width, mount.height))
                // A jump can bypass the prefetch margin. Size the new child
                // before this frame's dispatchDraw, without waiting for another layout.
                if (formulaViewport != null && mount.owner is DeferredCustomElementView && mount.owner.isViewportFormula) {
                    view.measure(View.MeasureSpec.makeMeasureSpec(mount.width, View.MeasureSpec.EXACTLY),
                        View.MeasureSpec.makeMeasureSpec(mount.height, View.MeasureSpec.EXACTLY))
                    view.layout(0, 0, mount.width, mount.height)
                }
            } else if (view.layoutParams.width != mount.width || view.layoutParams.height != mount.height) {
                view.layoutParams = FrameLayout.LayoutParams(mount.width, mount.height)
            }
            view.translationX = mount.x
            view.translationY = mount.y
            mount.owner.paintAndroidView(this)
            view.visibility = View.VISIBLE
        }
        // Preserve the final mount order without moving every attached view on every frame.
        var index = host.childCount - pendingViewMounts.size
        if (pendingViewMounts.keys.any { host.getChildAt(index++) !== it }) {
            pendingViewMounts.keys.forEach { host.bringChildToFront(it) }
        }
        customViewOwners.keys.retainAll(pendingViews)
        pendingViewMounts.values.forEach { mount ->
            (mount.owner as? DeferredCustomElementView)?.let { customViewOwners[mount.view] = it }
        }
        mountedViews.clear()
        mountedViews.addAll(pendingViews)
        pendingViewMounts.clear()
        mountedViewStates.clear()
    }

    object MainHandlerUtils {
        private val mainHandler: Handler = Handler(Looper.getMainLooper())
        @JvmStatic
        fun getMainHandler(): Handler {
            return mainHandler
        }
    }

    companion object {
        const val TAG = "com.tsuijunxi.markline.native.graphic.Graphics2D"

        private const val ACTION_SET_FONT = 0
        private const val ACTION_DRAW_TEXT = 7
        private const val ACTION_FILL_RECT = 10
        private const val ACTION_FILL_ROUND_RECT = 11
        private const val ACTION_DRAW_VIEW = 19
        private const val ACTION_DRAW_BITMAP = 20

        const val GLYPH_PATH_DRAWN = 0
        const val GLYPH_PATH_CANVAS_UNAVAILABLE = 1
        const val GLYPH_PATH_INVALID_COMMANDS = 2
        const val GLYPH_PATH_INVOCATION_FAILED = 3
        const val TEXT_TRANSACTION_READY = 0
        const val TEXT_TRANSACTION_COMMITTED = 0
        const val TEXT_TRANSACTION_CANVAS_UNAVAILABLE = 1
        const val TEXT_TRANSACTION_ALREADY_ACTIVE = 2
        const val TEXT_TRANSACTION_INVALID_SIZE = 3
        const val TEXT_TRANSACTION_ALLOCATION_FAILED = 4
        const val TEXT_TRANSACTION_NOT_ACTIVE = 5
        const val TEXT_TRANSACTION_COMMIT_FAILED = 6
        const val TEXT_TRANSACTION_BUDGET_EXCEEDED = 7
        private const val GLYPH_PATH_MOVE = 0
        private const val GLYPH_PATH_LINE = 1
        private const val GLYPH_PATH_QUAD = 2
        private const val GLYPH_PATH_CUBIC = 3
        private const val GLYPH_PATH_CLOSE = 4
        private const val MAX_GLYPH_PATH_VERBS = 65536
        private const val MAX_GLYPH_PATH_POINTS = 393216
        private const val MAX_TEXT_TRANSACTION_DIMENSION = 16384
        @Volatile private var textRenderBitmapPool = AndroidTextRenderBitmapPool()

        /** Drops idle images without replacing the pool or invalidating active transactions. */
        @JvmStatic
        fun trimTextRenderMemory() {
            textRenderBitmapPool.trim()
        }

        @JvmStatic
        @Synchronized
        fun configureTextRenderMemoryPolicy(policy: AndroidTextRenderMemoryPolicy): AndroidTextRenderMemoryPolicy {
            val applied = AndroidTextRenderMemoryPolicy(
                policy.maxBytes.coerceIn(1L, AndroidTextRenderBitmapPool.HARD_MAX_BYTES),
                policy.maxEntries.coerceIn(0, AndroidTextRenderBitmapPool.HARD_MAX_ENTRIES)
            )
            textRenderBitmapPool = AndroidTextRenderBitmapPool(applied.maxBytes, applied.maxEntries)
            return applied
        }
    }

    init {
        if (canvas != null) setCanvas(canvas)
        init()
    }

    @Keep
    fun getTextRenderViewportWidth(): Double {
        val host = canvas?.get() ?: return 0.0
        val width = if (textLayoutWidthFromRootView) rootView?.get()?.width ?: 0 else host.width
        return width.toDouble() / screenDensity.toDouble()
    }
}
