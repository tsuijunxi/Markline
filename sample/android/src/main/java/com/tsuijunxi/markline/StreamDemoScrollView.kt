//
//  StreamDemoScrollView.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.animation.ValueAnimator
import android.content.Context
import android.os.Build
import android.view.Choreographer
import android.view.MotionEvent
import android.view.View
import android.widget.ScrollView
import kotlin.math.abs
import kotlin.math.exp
import kotlin.math.roundToInt

internal class StreamDemoScrollView(context: Context) : ScrollView(context) {
    var body: View? = null
    private var bodyTop = 0
    private var following = true
    private var touching = false
    private var scheduled = false
    private var lastTick = 0L
    private var settleY = 0
    private val clock = Choreographer.getInstance()
    private val target: Int get() = ((getChildAt(0)?.height ?: 0) - height + paddingTop + paddingBottom).coerceAtLeast(0)
    private val resumeAfterScrolling = object : Runnable {
        override fun run() {
            if (touching || !isAttachedToWindow) return
            if (scrollY != settleY) {
                settleY = scrollY
                postDelayed(this, 80L)
            } else {
                following = abs(target - scrollY) <= 32f * resources.displayMetrics.density
                followLatest()
            }
        }
    }
    private val tick = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            scheduled = false
            if (!following || touching || !isAttachedToWindow || !isShown) { stopFollowingClock(); return }
            val elapsed = if (lastTick > 0L) (frameTimeNanos - lastTick) / 1e9 else 1.0 / (display?.refreshRate ?: 60f)
            lastTick = frameTimeNanos
            val distance = target - scrollY
            // Match iOS: retarget one clock instead of restarting an animation per row.
            val step = distance * (1.0 - exp(-elapsed.coerceAtMost(0.05) * 18.0))
            val next = if (abs(distance) <= 1) target else scrollY + step.roundToInt().let { if (it == 0) distance.compareTo(0) else it }
            scrollTo(scrollX, next)
            if (abs(target - scrollY) > 1) followLatest() else { scrollTo(scrollX, target); stopFollowingClock() }
        }
    }

    fun resetFollowing() {
        removeCallbacks(resumeAfterScrolling)
        stopFollowingClock()
        bodyTop = 0
        following = true
        scrollTo(0, 0)
    }

    fun stopFollowingClock() {
        clock.removeFrameCallback(tick)
        scheduled = false
        lastTick = 0L
    }

    private fun followLatest() {
        if (!following || touching || scheduled || !isAttachedToWindow || !isShown) return
        if (Build.VERSION.SDK_INT >= 26 && !ValueAnimator.areAnimatorsEnabled()) { scrollTo(scrollX, target); return }
        if (target == scrollY) return
        scheduled = true
        clock.postFrameCallback(tick)
    }

    override fun onLayout(changed: Boolean, l: Int, t: Int, r: Int, b: Int) {
        val previousY = scrollY
        val readingBody = bodyTop > 0 && previousY >= bodyTop
        super.onLayout(changed, l, t, r, b)
        val top = body?.top ?: 0
        // Keep the same body content under the reader when diagnostics wrap.
        if (readingBody && top != bodyTop) scrollTo(scrollX, (previousY + top - bodyTop).coerceIn(0, target))
        bodyTop = top
        followLatest()
    }

    override fun onInterceptTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_DOWN) {
            touching = true
            following = false
            removeCallbacks(resumeAfterScrolling)
            stopFollowingClock()
        }
        if (event.actionMasked == MotionEvent.ACTION_UP || event.actionMasked == MotionEvent.ACTION_CANCEL) finishTouch()
        return super.onInterceptTouchEvent(event)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val handled = super.onTouchEvent(event)
        if (event.actionMasked == MotionEvent.ACTION_UP || event.actionMasked == MotionEvent.ACTION_CANCEL) finishTouch()
        return handled
    }

    private fun finishTouch() {
        touching = false
        settleY = scrollY
        removeCallbacks(resumeAfterScrolling)
        postDelayed(resumeAfterScrolling, 80L)
    }

    override fun onDetachedFromWindow() {
        stopFollowingClock()
        removeCallbacks(resumeAfterScrolling)
        super.onDetachedFromWindow()
    }
}
