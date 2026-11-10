//
//  MarklineInitializer.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.graphic.AndroidSystemFontCatalog

@Keep
object MarklineInitializer {
    internal var application: Application? = null

    /** Loads the native library and installs services/font discovery once. Call with the application before building. */
    @JvmStatic
    @Synchronized
    fun init(application: Application) {
        MarklineInitializer.application = application
        if (MarklineEngine.isInitialized) return
        System.loadLibrary("markline")
        MarklineEngine.init()
        AndroidSystemFontCatalog.installIfAvailable()
    }
}
