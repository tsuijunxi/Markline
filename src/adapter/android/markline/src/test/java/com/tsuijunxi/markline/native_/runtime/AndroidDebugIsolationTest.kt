//
//  AndroidDebugIsolationTest.kt
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.runtime

import com.tsuijunxi.markline.BuildConfig
import com.tsuijunxi.markline.native_.utils.ILogger
import com.tsuijunxi.markline.native_.utils.Logger
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assume.assumeFalse
import org.junit.Test

/** Runs against the unshrunk Release library, without loading any native library. */
class AndroidDebugIsolationTest {
    @Test fun releaseDoesNotCallNativeTestCounters() {
        assumeFalse(BuildConfig.DEBUG)
        assertEquals(0, DocumentBuildSession.activeNativeBuilderHandlesForTesting())
        assertEquals(0, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
    }

    @Test fun releaseDoesNotEvaluateLogMessagesOrInvokeCustomLogger() {
        assumeFalse(BuildConfig.DEBUG)
        var calls = 0
        var evaluated = false
        val previous = Logger.customLogger
        Logger.customLogger = object : ILogger {
            override fun i(tag: String, msg: String) { ++calls }
            override fun w(tag: String, msg: String) { ++calls }
            override fun d(tag: String, msg: String) { ++calls }
            override fun e(tag: String, msg: String) { ++calls }
        }
        try {
            Logger.i("release", "ignored")
            Logger.w("release", "ignored")
            Logger.d("release", "ignored")
            Logger.e("release", "ignored")
            Logger.w("release", "ignored", IllegalStateException("ignored"))
            Logger.d("release") { evaluated = true; error("Release must not format diagnostic messages") }
            assertFalse(evaluated)
            assertEquals(0, calls)
        } finally { Logger.customLogger = previous }
    }
}
