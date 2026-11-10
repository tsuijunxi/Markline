//
//  BaseApplication.kt
//  Markline
//
//  Created by tsuijunxi on 2026/9/27 2:17 PM.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.app.Application
import com.tsuijunxi.markline.api.MarklineEngine

class BaseApplication : Application() {
    companion object {
        var instance: Application? = null
    }

    override fun onCreate() {
        super.onCreate()
        instance = this
        MarklineEngine.registerImageLoader(MarklineImageLoader)
    }
}
