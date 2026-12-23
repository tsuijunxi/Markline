//
//  ProcessRssSampler.kt
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.system.Os
import android.system.OsConstants
import java.io.Closeable
import java.io.FileInputStream
import java.nio.ByteBuffer
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicLong

/** Process RSS, not PSS or SDK-exclusive bytes. Reuses the buffer and proc descriptor. */
internal class ProcessRssSampler : Closeable {
    private val file = FileInputStream("/proc/self/statm")
    private val buffer = ByteBuffer.allocate(256)
    private val pageSize = Os.sysconf(OsConstants._SC_PAGESIZE)
    private var executor: java.util.concurrent.ScheduledExecutorService? = null
    val peak = AtomicLong()
    val reads = AtomicLong()
    val failures = AtomicLong()

    @Synchronized fun read(): Long {
        try {
            buffer.clear(); file.channel.position(0); file.channel.read(buffer)
            var spaces = 0; var resident = 0L
            for (i in 0 until buffer.position()) {
                val byte = buffer.get(i).toInt()
                if (byte == 32) { if (++spaces == 2) break }
                else if (spaces == 1 && byte in 48..57) resident = resident * 10 + byte - 48
            }
            check(resident > 0 && pageSize > 0)
            return resident * pageSize
        } catch (_: Exception) { failures.incrementAndGet(); return -1 }
    }
    fun start(baseline: Long) {
        peak.set(baseline)
        executor = Executors.newSingleThreadScheduledExecutor { task -> Thread(task, "markline-sample-rss").apply { isDaemon = true } }.also {
            it.scheduleAtFixedRate({
                val bytes = read(); reads.incrementAndGet()
                if (bytes > peak.get()) peak.set(bytes)
            }, 0, 10, TimeUnit.MILLISECONDS)
        }
    }
    fun stop() {
        executor?.shutdown()
        executor?.awaitTermination(1, TimeUnit.SECONDS)
        executor = null
    }
    override fun close() { stop(); file.close() }
}
