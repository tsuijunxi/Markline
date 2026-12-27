package com.tsuijunxi.markline.native_.runtime

import org.junit.Assert.assertEquals
import org.junit.Test

class AdaptiveBuildWindowTest {
    @Test fun firstAndSparseAppendsNeverWait() {
        val window = AdaptiveBuildWindow()
        for (i in 0L..10L) {
            window.enqueue(i * 50, append = true, hasPending = false)
            assertEquals(0, window.remainingMs(i * 50, 32))
        }
    }

    @Test fun aBurstCannotPushBackAnExistingDeadline() {
        val window = AdaptiveBuildWindow()
        window.enqueue(0, append = true, hasPending = false)
        window.enqueue(1, append = true, hasPending = true)
        assertEquals(0, window.remainingMs(1, 8))
        window.enqueue(2, append = true, hasPending = false)
        assertEquals(8, window.remainingMs(2, 8))
        for (i in 3L..10L) {
            window.enqueue(i, append = true, hasPending = true)
            assertEquals((10 - i).toInt(), window.remainingMs(i, 8))
        }
        assertEquals(0, window.remainingMs(25, 8))
    }

    @Test fun previousBuildCostControlsBurstThreshold() {
        val window = AdaptiveBuildWindow()
        window.enqueue(0, append = true, hasPending = false)
        window.enqueue(8, append = true, hasPending = false)
        assertEquals(0, window.remainingMs(8, 8))
        assertEquals(14, window.remainingMs(10, 16))
    }

    @Test fun replaceAndFinishFlushAPendingBurst() {
        val window = AdaptiveBuildWindow()
        window.enqueue(0, append = true, hasPending = false)
        window.enqueue(1, append = true, hasPending = false)
        assertEquals(7, window.remainingMs(2, 8))
        window.enqueue(2, append = false, hasPending = true)
        assertEquals(0, window.remainingMs(2, 8))
        window.enqueue(3, append = true, hasPending = false)
        assertEquals(0, window.remainingMs(3, 8))
    }
}
