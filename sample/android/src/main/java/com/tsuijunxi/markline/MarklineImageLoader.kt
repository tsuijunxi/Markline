//
//  MarklineImageLoader.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/09.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.graphics.drawable.Drawable
import android.widget.ImageView
import com.bumptech.glide.Glide
import com.bumptech.glide.load.DataSource
import com.bumptech.glide.load.engine.GlideException
import com.bumptech.glide.request.RequestListener
import com.bumptech.glide.request.target.Target
import com.tsuijunxi.markline.api.IImageLoader

object MarklineImageLoader : IImageLoader, IImageLoader.Cancellable {

    override fun cancel(imageview: ImageView) { Glide.with(imageview).clear(imageview) }

    override fun load(imageview: ImageView, url: String, callback: IImageLoader.ILoadResult?) {
        Glide.with(imageview)
            .load(url)
            .override(Target.SIZE_ORIGINAL)
            .dontTransform()
            .addListener(object : RequestListener<Drawable> {
                override fun onLoadFailed(e: GlideException?, model: Any?, target: Target<Drawable>?, isFirstResource: Boolean): Boolean {
                    if (com.tsuijunxi.markline.BuildConfig.DEBUG) android.util.Log.w("MarklineSample", "Image loading failed", e)
                    callback?.onLoadFailed()
                    return false
                }

                override fun onResourceReady(
                    resource: Drawable?,
                    model: Any?,
                    target: Target<Drawable>?,
                    dataSource: DataSource?,
                    isFirstResource: Boolean
                ): Boolean {
                    callback?.onLoadSuccess(resource?.intrinsicWidth ?: 0, resource?.intrinsicHeight ?: 0)
                    return false
                }

            })
            .into(imageview)
    }
}
