package com.tsuijunxi.markline.api

import android.widget.ImageView

/**
 * Bridge used by Markline image nodes to delegate image loading to the host app.
 */
interface IImageLoader {
    /** Receives a measured, request-local ImageView. Set its drawable on main; completion may run on any thread. */
    fun load(imageview: ImageView, url: String, callback: ILoadResult? = null)

    /** Optional capability; cancel/clear the exact receiver passed to load. */
    interface Cancellable {
        fun cancel(imageview: ImageView)
    }

    interface ILoadResult {
        fun onLoadFailed()
        fun onLoadSuccess()
        fun onLoadSuccess(intrinsicWidth: Int, intrinsicHeight: Int) { onLoadSuccess() }
    }
}
