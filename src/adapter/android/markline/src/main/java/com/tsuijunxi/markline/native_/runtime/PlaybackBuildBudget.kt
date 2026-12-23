//
//  PlaybackBuildBudget.kt
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.runtime

import kotlin.math.max

/** Same deadline safety estimate as core/stream/PlaybackBuildBudget.h.
 * Timing here controls scheduling in Release too; this is not profiling. */
internal class PlaybackBuildBudget {
    private var preparation = -1.0
    private var mount = -1.0
    fun observePreparation(seconds: Double) { preparation = observe(preparation, seconds) }
    fun observeMount(seconds: Double) { mount = observe(mount, seconds) }
    val leadSeconds: Double get() = if (preparation < 0) 0.5 else 0.05 + 1.5 * (preparation + max(0.0, mount))
    private fun observe(peak: Double, sample: Double): Double =
        if (!sample.isFinite() || sample < 0) peak else max(sample, max(0.0, peak) * 0.9)
}
