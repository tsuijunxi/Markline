//
//  CustomImageView.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.plugin

import android.content.Context
import android.os.Looper
import android.os.Handler
import com.tsuijunxi.markline.native_.utils.Logger
import android.view.View
import android.widget.ImageView
import android.widget.FrameLayout
import com.tsuijunxi.markline.api.IImageLoader
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.native_.utils.RetryImageLayout
import com.tsuijunxi.markline.native_.utils.screenDensity
import java.lang.ref.WeakReference
import kotlin.math.ceil

class CustomImageView @JvmOverloads constructor(width: MLSize, height: MLSize, depth: MLSize, private val src: String, private val alt: String = "") : CustomBaseView(width, height, depth) {
    private var generation = 0L
    private var requestView: ImageView? = null
    private var activeLoader: IImageLoader? = null

    internal fun matches(host: RetryImageLayout): Boolean = host.sourceUrl == src && host.altText == alt

    override fun createAndroidView(context: Context): View {
        val host = RetryImageLayout(context)
        androidView = WeakReference(host)
        host.altText = alt
        host.sourceUrl = src
        host.onResumeRequest = ::loadImage
        host.onCancelRequest = ::cancelImage
        host.setOnRetryClickListener { if (host.loadState == RetryImageLayout.LoadState.Failed) { cancelImage(); loadImage() } }
        return host
    }

    override fun getAndroidView(context: Context): View = super.getAndroidView(context).also { loadImage() }

    private fun loadImage() {
        val host = androidView?.get() as? RetryImageLayout ?: return
        if (host.loadState != RetryImageLayout.LoadState.Cancelled) return
        val request = ++generation
        host.showLoading()
        val loader = MarklineEngine.getImageLoader()
        if (loader == null || src.isBlank()) { host.showFailed(); return }
        val receiver = ImageView(host.context).apply { scaleType = ImageView.ScaleType.FIT_CENTER }
        val width = maxOf(1, ceil(getViewWidth() * screenDensity).toInt())
        val height = maxOf(1, ceil((maxOf(0.0, getViewHeight()) + maxOf(0.0, getViewDepth())) * screenDensity).toInt())
        receiver.layoutParams = FrameLayout.LayoutParams(width, height)
        receiver.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
        receiver.layout(0, 0, width, height)
        requestView = receiver
        activeLoader = loader
        val weakSelf = WeakReference(this)
        val callback = object : IImageLoader.ILoadResult {
            override fun onLoadFailed() = complete(false)
            override fun onLoadSuccess() = complete(true)
            override fun onLoadSuccess(intrinsicWidth: Int, intrinsicHeight: Int) = complete(true, intrinsicWidth, intrinsicHeight)
            private fun complete(success: Boolean, width: Int = 0, height: Int = 0) {
                mainHandler.post { weakSelf.get()?.completeLoad(request, success, width, height) }
            }
        }
        try { loader.load(receiver, src, callback) } catch (error: RuntimeException) {
            Logger.w("Markline", "Image loader failed", error)
            callback.onLoadFailed()
        }
    }

    private fun completeLoad(request: Long, success: Boolean, width: Int, height: Int) {
        val host = androidView?.get() as? RetryImageLayout ?: return
        if (request != generation || host.loadState != RetryImageLayout.LoadState.Loading) return
        val drawable = requestView?.drawable
        if (!success || drawable == null) { host.showFailed(); return }
        host.imageView.setImageDrawable(drawable)
        host.showLoaded()
        MarklineEngine.publishImageIntrinsicSize(src, if (width > 0) width else drawable.intrinsicWidth, if (height > 0) height else drawable.intrinsicHeight)
    }

    private fun cancelImage() {
        ++generation
        (androidView?.get() as? RetryImageLayout)?.showCancelled()
        val receiver = requestView
        val loader = activeLoader
        requestView = null
        activeLoader = null
        if (receiver != null && loader is IImageLoader.Cancellable) {
            try { loader.cancel(receiver) } catch (error: RuntimeException) { Logger.w("Markline", "Image cancellation failed", error) }
        }
    }

    private companion object { val mainHandler = Handler(Looper.getMainLooper()) }
}
