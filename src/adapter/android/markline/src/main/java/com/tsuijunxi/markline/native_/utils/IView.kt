//
//  IView.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.utils

import android.content.Context
import android.view.View
import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.graphic.Graphics2D

@Keep
interface IView {

    /** Sets the attachment's horizontal position in logical document units. */
    fun setX(x: Double)

    /** Sets the attachment's vertical position in logical document units. */
    fun setY(y: Double)

    /** Returns measured width in logical units, before conversion to Android View pixels. */
    fun getViewWidth(): Double

    /** Returns space above the baseline in logical units. */
    fun getViewHeight(): Double

    /** Returns space below the baseline in logical units; total height is height + depth. */
    fun getViewDepth(): Double

    /** Creates or returns the native View on the main thread. */
    fun getAndroidView(context: Context): View

    /** Draws or mounts the native attachment using the supplied main-thread canvas wrapper. */
    fun paintAndroidView(graphics2D: Graphics2D)
}

/** Optional pure-data size update, applied before native creation/mounting. */
@Keep
interface LayoutSizedView {
    fun setLayoutSize(width: Double, height: Double, depth: Double)
}
