package com.tsuijunxi.markline.native_.utils

import android.content.res.Resources

/**
 * @Author: tsuijunxi
 * @Date:   2023/04/06
 */

val res: Resources = Resources.getSystem()
val screenWidth
    get() = res.displayMetrics.widthPixels

val screenDensity
    get() = res.displayMetrics.density

val scaledDensity
    get() = res.displayMetrics.scaledDensity
