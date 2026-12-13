//
//  ICustomViewGenerator.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.plugin

import com.tsuijunxi.markline.api.CustomViewMeasureContext

import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.utils.IView

@Keep
interface ICustomViewGenerator {
    /**
     * Creates an attachment wrapper on the build thread; null declines the attachment.
     * Delay Android View creation/mutation until getAndroidView is called on main.
     */
    fun createView(name: String, attribute: Map<String, String>): IView?

    /** Returns [width, height, depth] in logical dp; height + depth is total height. Runs on the build thread. */
    fun layoutView(name: String, attribute: Map<String, String>): FloatArray

}

/** Optional extension; legacy generators keep their existing fixed-size protocol. */
@Keep
interface IConstrainedCustomViewGenerator : ICustomViewGenerator {
    fun measureView(name: String, attribute: Map<String, String>, context: com.tsuijunxi.markline.api.CustomViewMeasureContext): FloatArray
}
