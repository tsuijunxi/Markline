package com.tsuijunxi.markline

import android.app.Application
import com.tsuijunxi.markline.api.MarklineEngine

/**
 * @Author: tsuijunxi
 * @Date:   2023/9/27 2:17 PM
 */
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
