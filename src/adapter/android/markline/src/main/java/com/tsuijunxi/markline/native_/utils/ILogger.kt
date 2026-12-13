//
//  ILogger.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.utils

import androidx.annotation.Keep

@Keep
interface ILogger {
    fun i(tag: String, msg: String)
    fun w(tag: String, msg: String)
    fun d(tag: String, msg: String)
    fun e(tag: String, msg: String)
}
