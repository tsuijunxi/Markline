//
//  MarklineRelayoutTelemetryTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.runtime

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.Assume.assumeTrue
import org.junit.Assume.assumeFalse
import com.tsuijunxi.markline.BuildConfig

class MarklineRelayoutTelemetryTest {
    @Test fun requestIdentitySurvivesFailureWithoutDependingOnDiagnostics() {
        val coordinator = MarklineRelayoutCoordinator()
        val old = coordinator.request(240.0, false, false)
        val current = coordinator.request(480.0, false, false)
        assertTrue(!coordinator.isCurrent(old))
        assertTrue(coordinator.isCurrent(current))
        assertEquals(MarklineRelayoutState.FAILED, coordinator.complete(current, true, false))
        assertTrue(coordinator.isCurrent(current))
        assertTrue(!coordinator.isCurrent(old))
        coordinator.detach()
        assertTrue(!coordinator.isCurrent(current))
    }

    @Test fun debugCountersSurviveStateTransitionsAndStaleCompletion() {
        assumeTrue(BuildConfig.DEBUG)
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

    @Test fun releasePreservesSchedulingWithoutCollectingTelemetry() {
        assumeFalse(BuildConfig.DEBUG)
        val coordinator = MarklineRelayoutCoordinator()
        val initial = coordinator.snapshot()
        coordinator.noteDropped(2)
        val stale = coordinator.request(240.0, false, false)
        val current = coordinator.request(640.0, false, false)
        assertEquals(stale.generation + 1, current.generation)
        assertTrue(coordinator.markBuilding(current))
        assertEquals(MarklineRelayoutState.SUPERSEDED, coordinator.complete(stale, true, true))
        assertEquals(MarklineRelayoutState.ADOPTED, coordinator.complete(current, true, true))
        assertEquals(current.generation + 1, coordinator.detach())
        assertEquals(MarklineRelayoutState.SUPERSEDED, coordinator.complete(current, true, true))
        val failed = coordinator.request(480.0, false, false)
        assertEquals(MarklineRelayoutState.FAILED, coordinator.complete(failed, true, false))
        assertEquals(initial, coordinator.snapshot())
    }

}
