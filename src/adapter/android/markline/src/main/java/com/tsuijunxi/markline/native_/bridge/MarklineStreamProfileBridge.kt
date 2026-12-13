//
//  MarklineStreamProfileBridge.kt
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.bridge

import com.tsuijunxi.markline.api.MarklineStreamProfile
import com.tsuijunxi.markline.api.MarklineStreamParseMode

/** Keeps the private native profile field order separate from stream lifecycle code. */
internal object MarklineStreamProfileBridge {
    fun decode(values: LongArray, fallbackReason: String, metrics: Map<String, Long>): MarklineStreamProfile =
        MarklineStreamProfile(
            parseMode = MarklineStreamParseMode.values().getOrElse(values.getOrElse(5) { 0L }.toInt()) { MarklineStreamParseMode.FULL },
            inputBytes = values.getOrElse(6) { 0L },
            parsedBytes = values.getOrElse(7) { 0L },
            blockCount = values.getOrElse(8) { 0L },
            reusedAstBlockCount = values.getOrElse(9) { 0L },
            reusedRenderObjectBlockCount = values.getOrElse(10) { 0L },
            parseDurationMillis = values.getOrElse(11) { 0L }.toDouble() / 1_000_000.0,
            layoutDurationMillis = values.getOrElse(12) { 0L }.toDouble() / 1_000_000.0,
            totalDurationMillis = values.getOrElse(13) { 0L }.toDouble() / 1_000_000.0,
            fallbackReason = fallbackReason,
            renderObjectReuseEnabled = values.getOrElse(14) { 1L } != 0L,
            reuseCheckDurationMillis = values.getOrElse(15) { 0L }.toDouble() / 1_000_000.0,
            cloneDurationMillis = values.getOrElse(16) { 0L }.toDouble() / 1_000_000.0,
            renderObjectBuildDurationMillis = values.getOrElse(17) { 0L }.toDouble() / 1_000_000.0,
            measureLayoutDurationMillis = values.getOrElse(18) { 0L }.toDouble() / 1_000_000.0,
            publicationDurationMillis = values.getOrElse(19) { 0L }.toDouble() / 1_000_000.0,
            layoutSetupDurationMillis = values.getOrElse(20) { 0L }.toDouble() / 1_000_000.0,
            measureDurationMillis = values.getOrElse(21) { 0L }.toDouble() / 1_000_000.0,
            placementDurationMillis = values.getOrElse(22) { 0L }.toDouble() / 1_000_000.0,
            nodeIdentityDurationMillis = values.getOrElse(23) { 0L }.toDouble() / 1_000_000.0,
            fragmentProjectionDurationMillis = values.getOrElse(24) { 0L }.toDouble() / 1_000_000.0,
            interactionIndexDurationMillis = values.getOrElse(25) { 0L }.toDouble() / 1_000_000.0,
            parserDurationMillis = values.getOrElse(26) { 0L }.toDouble() / 1_000_000.0,
            astCloneDurationMillis = values.getOrElse(27) { 0L }.toDouble() / 1_000_000.0,
            snapshotDurationMillis = values.getOrElse(28) { 0L }.toDouble() / 1_000_000.0,
            prepareDurationMillis = values.getOrElse(29) { 0L }.toDouble() / 1_000_000.0,
            baselineCommitDurationMillis = values.getOrElse(30) { 0L }.toDouble() / 1_000_000.0,
            buildMetrics = metrics
        )
}
