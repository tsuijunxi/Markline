//
//  MarklineLatestOnlyExecutor.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.runtime

import java.util.concurrent.LinkedBlockingDeque
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit

internal interface MarklineDroppableTask : Runnable {
    fun onDropped()
}

internal class MarklineLatestOnlyExecutor(threadName: String) {
    @Volatile private var workerThread: Thread? = null
    private val queue = LinkedBlockingDeque<Runnable>(1)
    private val executor = ThreadPoolExecutor(1, 1, 0L, TimeUnit.MILLISECONDS, queue) { runnable ->
        Thread(runnable, threadName).apply { isDaemon = true; workerThread = this }
    }

    @Synchronized
    fun execute(task: Runnable): Boolean {
        if (executor.isShutdown) {
            (task as? MarklineDroppableTask)?.onDropped()
            return true
        }
        val removed = queue.pollLast()
        (removed as? MarklineDroppableTask)?.onDropped()
        val dropped = removed != null
        return try {
            executor.execute(task)
            dropped
        } catch (_: RejectedExecutionException) {
            (task as? MarklineDroppableTask)?.onDropped()
            true
        }
    }

    @Synchronized fun shutdownNow(): Int {
        val pending = executor.shutdownNow()
        pending.forEach { (it as? MarklineDroppableTask)?.onDropped() }
        return pending.size
    }
    fun isShutdown(): Boolean = executor.isShutdown

    fun checkWorkerThread() {
        check(Thread.currentThread() === workerThread) { "Build access must run on this executor's worker" }
    }
}
