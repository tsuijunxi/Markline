//
//  ScreenUtil.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.utils

import android.content.res.Resources

val res: Resources = Resources.getSystem()
val screenWidth
    get() = res.displayMetrics.widthPixels

val screenDensity
    get() = res.displayMetrics.density

val scaledDensity
    get() = res.displayMetrics.scaledDensity
