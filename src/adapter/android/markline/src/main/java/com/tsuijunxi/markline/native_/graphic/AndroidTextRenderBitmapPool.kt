//
//  AndroidTextRenderBitmapPool.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import android.graphics.Bitmap
import android.graphics.Color
import androidx.annotation.Keep
import java.util.ArrayDeque

@Keep
class AndroidTextRenderBitmapPool @JvmOverloads constructor(maxBytes: Long = DEFAULT_MAX_BYTES, maxEntries: Int = DEFAULT_MAX_ENTRIES) {
    data class AcquireResult(val status: Int, val bitmap: Bitmap? = null, val reused: Boolean = false)

    private val maxBytes = maxBytes.coerceIn(1L, HARD_MAX_BYTES)
    private val maxEntries = maxEntries.coerceIn(0, HARD_MAX_ENTRIES)
    private val available = ArrayDeque<Bitmap>()
    private var retainedBytes = 0L

    @Synchronized
    fun acquire(width: Int, height: Int): AcquireResult {
        val requiredBytes = byteCount(width, height)
        if (requiredBytes <= 0L || requiredBytes > maxBytes) {
            return AcquireResult(STATUS_BUDGET_EXCEEDED)
        }
        val iterator = available.iterator()
        while (iterator.hasNext()) {
            val candidate = iterator.next()
            if (!candidate.isRecycled && candidate.width == width && candidate.height == height) {
                iterator.remove()
                retainedBytes -= candidate.allocationByteCount.toLong()
                candidate.eraseColor(Color.TRANSPARENT)
                return AcquireResult(STATUS_READY, candidate, true)
            }
        }
        return try {
            val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
            AcquireResult(STATUS_READY, bitmap)
        } catch (_: RuntimeException) {
            AcquireResult(STATUS_ALLOCATION_FAILED)
        } catch (_: OutOfMemoryError) {
            AcquireResult(STATUS_ALLOCATION_FAILED)
        }
    }

    @Synchronized
    fun release(bitmap: Bitmap?) {
        if (bitmap == null || bitmap.isRecycled) return
        val bytes = bitmap.allocationByteCount.toLong()
        if (bytes <= 0L || bytes > maxBytes || maxEntries <= 0) {
            bitmap.recycle()
            return
        }
        while (available.isNotEmpty() && (available.size >= maxEntries || retainedBytes + bytes > maxBytes)) {
            val evicted = available.removeFirst()
            retainedBytes -= evicted.allocationByteCount.toLong()
            evicted.recycle()
        }
        if (retainedBytes + bytes <= maxBytes && available.size < maxEntries) {
            bitmap.eraseColor(Color.TRANSPARENT)
            available.addLast(bitmap)
            retainedBytes += bytes
        } else {
            bitmap.recycle()
        }
    }

    /** Releases only idle buffers; acquired/committed images stay owned by their caller. */
    @Synchronized fun trim() {
        while (available.isNotEmpty()) available.removeFirst().recycle()
        retainedBytes = 0L
    }

    @Synchronized fun retainedEntryCount(): Int = available.size
    @Synchronized fun retainedByteCount(): Long = retainedBytes

    companion object {
        const val STATUS_READY = 0
        const val STATUS_BUDGET_EXCEEDED = 1
        const val STATUS_ALLOCATION_FAILED = 2
        const val DEFAULT_MAX_BYTES = 32L * 1024L * 1024L
        const val DEFAULT_MAX_ENTRIES = 2
        const val HARD_MAX_BYTES = 128L * 1024L * 1024L
        const val HARD_MAX_ENTRIES = 8

        private fun byteCount(width: Int, height: Int): Long {
            if (width <= 0 || height <= 0) return -1L
            val pixels = width.toLong() * height.toLong()
            if (pixels > Long.MAX_VALUE / 4L) return -1L
            return pixels * 4L
        }
    }
}
