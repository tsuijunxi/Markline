//
//  IImageLoader.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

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
        /** Cancels or clears this request-local receiver; Markline still rejects late completions. */
        fun cancel(imageview: ImageView)
    }

    interface ILoadResult {
        /** Completes the request with failure; report one terminal result per load. */
        fun onLoadFailed()
        /** Completes successfully after installing the drawable on main; intrinsic size is inferred when available. */
        fun onLoadSuccess()
        /** Completes successfully with intrinsic pixel dimensions; use positive width/height. */
        fun onLoadSuccess(intrinsicWidth: Int, intrinsicHeight: Int) { onLoadSuccess() }
    }
}
