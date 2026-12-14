//
//  MarklineLatestOnlyExecutorTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.runtime

import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test

class MarklineLatestOnlyExecutorTest {
    @Test fun rejectsAccessOutsideItsWorker() {
        val executor = MarklineLatestOnlyExecutor("build-test")
        val completed = CountDownLatch(1)
        val failure = AtomicReference<Throwable>()
        try {
            try {
                executor.checkWorkerThread()
                fail("Caller is not the build worker")
            } catch (_: IllegalStateException) {}
            executor.execute(Runnable {
                try { executor.checkWorkerThread() }
                catch (error: Throwable) { failure.set(error) }
                finally { completed.countDown() }
            })
            assertTrue(completed.await(5, TimeUnit.SECONDS))
            assertNull(failure.get())
        } finally { executor.shutdownNow() }
    }

    @Test fun distinguishesExecutorsWithTheSameThreadName() {
        val first = MarklineLatestOnlyExecutor("same-build-name")
        val second = MarklineLatestOnlyExecutor("same-build-name")
        val ready = CountDownLatch(1)
        val completed = CountDownLatch(1)
        val failure = AtomicReference<Throwable>()
        try {
            second.execute(Runnable { ready.countDown() })
            assertTrue(ready.await(5, TimeUnit.SECONDS))
            first.execute(Runnable {
                try {
                    first.checkWorkerThread()
                    try {
                        second.checkWorkerThread()
                        fail("Another executor's worker must be rejected")
                    } catch (_: IllegalStateException) {}
                } catch (error: Throwable) { failure.set(error) }
                finally { completed.countDown() }
            })
            assertTrue(completed.await(5, TimeUnit.SECONDS))
            assertNull(failure.get())
        } finally {
            first.shutdownNow()
            second.shutdownNow()
        }
    }
    @Test fun signalBeforeAwaitDoesNotLoseUrgentWake() {
        val executor = MarklineLatestOnlyExecutor("wake-test")
        try {
            val generation = executor.wakeGeneration()
            executor.signalChange()
            val start = System.nanoTime()
            executor.awaitChange(generation, 5000)
            assertTrue("A signal between decision and wait must bypass the wait", System.nanoTime() - start < TimeUnit.SECONDS.toNanos(1))
        } finally { executor.shutdownNow() }
    }

    @Test fun signalInterruptsTimedWait() {
        val executor = MarklineLatestOnlyExecutor("wake-test")
        val started = CountDownLatch(1)
        val completed = CountDownLatch(1)
        val failure = AtomicReference<Throwable>()
        try {
            val generation = executor.wakeGeneration()
            executor.execute(Runnable {
                try { started.countDown(); executor.awaitChange(generation, 5000) }
                catch (error: Throwable) { failure.set(error) }
                finally { completed.countDown() }
            })
            assertTrue(started.await(2, TimeUnit.SECONDS))
            executor.signalChange()
            assertTrue("Urgent input wakes the worker", completed.await(1, TimeUnit.SECONDS))
            assertNull(failure.get())
        } finally { executor.shutdownNow() }
    }

}
