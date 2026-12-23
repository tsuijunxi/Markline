//
//  RetryImageLayout.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.utils

import android.content.Context
import android.graphics.Color
import android.util.AttributeSet
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.view.accessibility.AccessibilityEvent
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.TextView
import android.widget.ProgressBar
import com.tsuijunxi.markline.R

class RetryImageLayout @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
    defStyleAttr: Int = 0
) : FrameLayout(context, attrs, defStyleAttr) {
    internal enum class LoadState { Loading, Loaded, Failed, Cancelled }
    internal var loadState = LoadState.Cancelled
        private set
    internal var onResumeRequest: (() -> Unit)? = null
    internal var onCancelRequest: (() -> Unit)? = null
    internal var altText: String = ""
    internal var sourceUrl: String = ""
    private var lastAccessibilityState: LoadState? = null
    val imageView: ImageView
    private val retryView: TextView
    private val stateView: TextView
    private val progressView: ProgressBar

    init {
        LayoutInflater.from(context).inflate(R.layout.markline_retry_image_layout, this, true)
        imageView = findViewById(R.id.markline_image_iv)
        retryView = findViewById(R.id.markline_image_retry_tv)
        stateView = findViewById(R.id.markline_image_state_tv)
        progressView = findViewById(R.id.markline_image_progress)
    }

    internal fun showLoading() {
        setBackgroundColor(0xfff4f4f4.toInt())
        loadState = LoadState.Loading
        stateView.text = altText
        stateView.visibility = View.VISIBLE
        progressView.visibility = View.VISIBLE
        retryView.visibility = View.GONE
        notifyReadingStateChanged()
    }

    internal fun showLoaded() {
        setBackgroundColor(Color.TRANSPARENT)
        loadState = LoadState.Loaded
        stateView.visibility = View.GONE
        progressView.visibility = View.GONE
        retryView.visibility = View.GONE
        notifyReadingStateChanged()
    }

    internal fun showFailed() {
        loadState = LoadState.Failed
        stateView.visibility = View.GONE
        progressView.visibility = View.GONE
        retryView.text = if (altText.isBlank()) context.getString(R.string.markline_image_retry_text) else altText + "\n" + context.getString(R.string.markline_image_retry_text)
        retryView.visibility = View.VISIBLE
        notifyReadingStateChanged()
    }

    internal fun showCancelled() {
        setBackgroundColor(0xfff4f4f4.toInt())
        loadState = LoadState.Cancelled
        imageView.setImageDrawable(null)
        stateView.text = altText
        stateView.visibility = View.VISIBLE
        progressView.visibility = View.GONE
        retryView.visibility = View.GONE
        notifyReadingStateChanged()
    }

    internal fun performRetry(): Boolean = loadState == LoadState.Failed && retryView.performClick()

    private fun notifyReadingStateChanged() {
        if (lastAccessibilityState == loadState) return
        lastAccessibilityState = loadState
        var ancestor = parent as? View
        while (ancestor != null) {
            if (ancestor.importantForAccessibility == View.IMPORTANT_FOR_ACCESSIBILITY_YES) {
                ancestor.sendAccessibilityEvent(AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED)
                return
            }
            ancestor = ancestor.parent as? View
        }
    }

    fun setRetryVisible(visible: Boolean) { if (visible) showFailed() else showLoading() }
    fun setOnRetryClickListener(listener: OnClickListener?) {
        retryView.setOnClickListener(listener)
    }
    override fun onAttachedToWindow() { super.onAttachedToWindow(); onResumeRequest?.invoke() }
    override fun onDetachedFromWindow() { pauseRequest(); super.onDetachedFromWindow() }

    // A temporary detach must not clear a completed drawable (or its loader ownership).
    private fun pauseRequest() {
        if (loadState == LoadState.Loading) onCancelRequest?.invoke()
    }

    companion object {
        internal fun pauseRequestsIn(root: View) {
            if (root is RetryImageLayout) root.pauseRequest()
            if (root is ViewGroup) for (index in 0 until root.childCount) pauseRequestsIn(root.getChildAt(index))
        }

        internal fun cancelRequestsIn(root: View) {
            if (root is RetryImageLayout) root.onCancelRequest?.invoke()
            if (root is ViewGroup) for (index in 0 until root.childCount) cancelRequestsIn(root.getChildAt(index))
        }
    }
}
