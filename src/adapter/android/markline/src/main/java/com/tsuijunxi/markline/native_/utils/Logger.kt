package com.tsuijunxi.markline.native_.utils

import android.util.Log
import androidx.annotation.Keep
import com.tsuijunxi.markline.BuildConfig
import com.tsuijunxi.markline.api.MarklineEngine

/**
 * @Author: tsuijunxi
 * @Date:   2023/04/06
 */

@Keep
object Logger : ILogger {
    var customLogger: ILogger? = null

    override fun i(tag: String, msg: String) {
        if (!BuildConfig.DEBUG || !MarklineEngine.debugMode) return
        if (customLogger != null) {
            customLogger?.i(tag, msg)
        } else {
            Log.i(tag, msg)
        }
    }

    override fun w(tag: String, msg: String) {
        if (!MarklineEngine.debugMode) return
        if (customLogger != null) {
            customLogger?.w(tag, msg)
        } else {
            Log.w(tag, msg)
        }
    }

    override fun d(tag: String, msg: String) {
        if (!BuildConfig.DEBUG || !MarklineEngine.debugMode) return
        if (customLogger != null) {
            customLogger?.d(tag, msg)
        } else {
            Log.d(tag, msg)
        }
    }

    override fun e(tag: String, msg: String) {
        if (!MarklineEngine.debugMode) return
        if (customLogger != null) {
            customLogger?.e(tag, msg)
        } else {
            Log.e(tag, msg)
        }
    }

    /** Avoids message interpolation and toString() calls when diagnostics are disabled. */
    inline fun d(tag: String, message: () -> String) {
        if (BuildConfig.DEBUG && MarklineEngine.debugMode) d(tag, message())
    }

}
