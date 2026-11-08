package com.tsuijunxi.markline.native_.utils

import androidx.annotation.Keep

/**
 * @Author: tsuijunxi
 * @Date:   2023/04/06
 */

@Keep
interface ILogger {
    fun i(tag: String, msg: String)
    fun w(tag: String, msg: String)
    fun d(tag: String, msg: String)
    fun e(tag: String, msg: String)
}