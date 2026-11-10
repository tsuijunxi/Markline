//
//  MarklineRelayoutTelemetryTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class MarklineRelayoutTelemetryTest {
    @Test fun countersSurviveStateTransitionsAndStaleCompletion() {
        val coordinator = MarklineRelayoutCoordinator()
        coordinator.noteDropped(2)
        coordinator.noteDropped(0)
        coordinator.noteDropped(-1)
        val stale = coordinator.request(240.0, false, false)
        val current = coordinator.request(640.0, false, false)
        assertTrue(coordinator.markBuilding(current))
        val building = coordinator.snapshot()
        assertEquals(MarklineRelayoutState.SUPERSEDED, coordinator.complete(stale, true, true))
        assertEquals(building.copy(supersededBuilds = 1), coordinator.snapshot())
        assertEquals(MarklineRelayoutState.ADOPTED, coordinator.complete(current, true, true))
        assertEquals(2L, coordinator.snapshot().droppedBuilds)
        assertEquals(1L, coordinator.snapshot().supersededBuilds)
        assertEquals("wide", coordinator.snapshot().widthBucket)
        val detachedGeneration = coordinator.detach()
        assertEquals(detachedGeneration, coordinator.snapshot().generation)
        assertEquals("unknown", coordinator.snapshot().widthBucket)
        assertEquals(2L, coordinator.snapshot().supersededBuilds)
        val failed = coordinator.request(480.0, false, false)
        assertEquals(MarklineRelayoutState.FAILED, coordinator.complete(failed, true, false))
        assertEquals(2L, coordinator.snapshot().droppedBuilds)
        assertEquals(2L, coordinator.snapshot().supersededBuilds)
    }
}
