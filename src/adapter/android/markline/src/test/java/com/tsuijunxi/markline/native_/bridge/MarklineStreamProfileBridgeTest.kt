//
//  MarklineStreamProfileBridgeTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.bridge

import com.tsuijunxi.markline.api.MarklineStreamParseMode

import org.junit.Assert.*
import org.junit.Test

class MarklineStreamProfileBridgeTest {
    @Test fun nativeFieldOrderAndNanosecondConversionRemainCompatible() {
        val values = LongArray(31)
        values[5] = 3; values[6] = 512; values[7] = 200; values[8] = 3
        values[13] = 25_000_000; values[14] = 1; values[16] = 1_000_000
        values[29] = 20_000_000; values[30] = 5_000_000
        val metrics = mapOf("commandCount" to 17L)
        val profile = MarklineStreamProfileBridge.decode(values, "reference-definition", metrics)
        assertEquals(MarklineStreamParseMode.FULL_FALLBACK, profile.parseMode)
        assertEquals(512L, profile.inputBytes); assertEquals(200L, profile.parsedBytes)
        assertEquals(3L, profile.blockCount); assertTrue(profile.renderObjectReuseEnabled)
        assertEquals(25.0, profile.totalDurationMillis, 0.000001)
        assertEquals(20.0, profile.prepareDurationMillis, 0.000001)
        assertEquals(5.0, profile.baselineCommitDurationMillis, 0.000001)
        assertEquals(1.0, profile.cloneDurationMillis, 0.000001)
        assertEquals("reference-definition", profile.fallbackReason)
        assertSame(metrics, profile.buildMetrics)
    }

    @Test fun emptyMetricsAreReusedAndMissingFieldsKeepTheirDefaults() {
        val empty = emptyMap<String, Long>()
        val profile = MarklineStreamProfileBridge.decode(longArrayOf(), "", empty)
        assertSame(empty, profile.buildMetrics)
        assertEquals(MarklineStreamParseMode.FULL, profile.parseMode)
        assertEquals(0L, profile.inputBytes); assertTrue(profile.renderObjectReuseEnabled)
        assertEquals(0.0, profile.totalDurationMillis, 0.0)
    }
}
