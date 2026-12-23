//
//  PlaybackBuildBudgetTest.kt
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.runtime

import org.junit.Assert.*
import org.junit.Test

class PlaybackBuildBudgetTest {
    @Test fun preparationAndMountDetermineSafetyLead() {
        val budget = PlaybackBuildBudget()
        assertEquals(0.5, budget.leadSeconds, 0.0)
        budget.observePreparation(0.010); budget.observeMount(0.002)
        assertEquals(0.068, budget.leadSeconds, 1e-12)
        budget.observePreparation(0.100)
        assertEquals(0.203, budget.leadSeconds, 1e-12)
        budget.observePreparation(0.001)
        assertEquals(0.188, budget.leadSeconds, 1e-12)
    }
    @Test fun invalidClocksAreIgnoredAndSafetyMarginDoesNotDisappear() {
        val budget = PlaybackBuildBudget()
        budget.observePreparation(Double.NaN)
        assertEquals(0.5, budget.leadSeconds, 0.0)
        budget.observePreparation(0.0); budget.observeMount(0.0)
        assertEquals(0.05, budget.leadSeconds, 0.0)
        budget.observePreparation(Double.POSITIVE_INFINITY); budget.observeMount(-1.0)
        assertEquals(0.05, budget.leadSeconds, 0.0)
    }
}
