//
//  MarklineRelayoutCoordinatorTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.runtime.MarklineLatestOnlyExecutor
import com.tsuijunxi.markline.native_.runtime.MarklineRelayoutAction
import com.tsuijunxi.markline.native_.runtime.MarklineRelayoutCoordinator
import com.tsuijunxi.markline.native_.runtime.MarklineRelayoutState

import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.util.Collections
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

@RunWith(AndroidJUnit4::class)
class MarklineRelayoutCoordinatorTest {
    @Test
    fun rapidResizeRebindDetachAndFailureAreGenerationFenced() {
        val coordinator = MarklineRelayoutCoordinator()
        val first = coordinator.request(320.0, false, false)
        assertTrue(coordinator.markBuilding(first))
        val second = coordinator.request(480.0, false, false)
        assertFalse(coordinator.markBuilding(first))
        assertEquals(MarklineRelayoutState.SUPERSEDED, coordinator.complete(first, true, true))
        assertEquals(MarklineRelayoutState.SCHEDULED.wireName, coordinator.snapshot().state)

        assertTrue(coordinator.markBuilding(second))
        assertEquals(MarklineRelayoutState.SUPERSEDED, coordinator.complete(second, false, true))
        assertEquals(MarklineRelayoutState.SUPERSEDED.wireName, coordinator.snapshot().state)

        val failed = coordinator.request(600.0, false, false)
        assertEquals(MarklineRelayoutState.FAILED, coordinator.complete(failed, true, false))
        val detached = coordinator.request(700.0, false, false)
        coordinator.detach()
        assertEquals(MarklineRelayoutState.SUPERSEDED, coordinator.complete(detached, true, true))
    }

    @Test
    fun customViewsRequireAHostHandlerAndTelemetryIsBucketed() {
        val coordinator = MarklineRelayoutCoordinator()
        val blocked = coordinator.request(280.0, true, false)
        assertEquals(MarklineRelayoutAction.NONE, blocked.action)
        assertEquals(MarklineRelayoutState.CUSTOM_HANDLER_REQUIRED.wireName, coordinator.snapshot().state)
        assertEquals("compact", coordinator.snapshot().widthBucket)
        val delegated = coordinator.request(1000.0, true, true)
        assertEquals(MarklineRelayoutAction.HOST_HANDLER, delegated.action)
        assertEquals(MarklineRelayoutState.ADOPTED, coordinator.complete(delegated, true, true))
        assertEquals("extra-wide", coordinator.snapshot().widthBucket)
    }

    @Test
    fun latestOnlyExecutorDropsOnlyTheQueuedMiddleBuild() {
        val executor = MarklineLatestOnlyExecutor("markline-relayout-test")
        val firstStarted = CountDownLatch(1)
        val releaseFirst = CountDownLatch(1)
        val finished = CountDownLatch(2)
        val values = Collections.synchronizedList(mutableListOf<Int>())
        assertFalse(executor.execute(Runnable {
            firstStarted.countDown()
            releaseFirst.await()
            values.add(1)
            finished.countDown()
        }))
        assertTrue(firstStarted.await(2, TimeUnit.SECONDS))
        assertFalse(executor.execute(Runnable { values.add(2) }))
        assertTrue(executor.execute(Runnable { values.add(3); finished.countDown() }))
        releaseFirst.countDown()
        assertTrue(finished.await(2, TimeUnit.SECONDS))
        assertEquals(listOf(1, 3), values)
        executor.shutdownNow()
    }
}
