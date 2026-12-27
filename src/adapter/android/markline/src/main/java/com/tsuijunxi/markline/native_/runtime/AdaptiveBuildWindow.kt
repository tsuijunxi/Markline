package com.tsuijunxi.markline.native_.runtime

/**
 * Accessed under the stream lock. Only wait when another append is likely
 * within the native build budget. Replacing pending work never moves its deadline.
 */
internal class AdaptiveBuildWindow {
    private var lastAppendMs = -1L
    private var pendingSinceMs = 0L
    private var gapMs = Long.MAX_VALUE

    fun enqueue(nowMs: Long, append: Boolean, hasPending: Boolean) {
        if (!append || !hasPending) {
            pendingSinceMs = nowMs
            gapMs = if (append && lastAppendMs >= 0) nowMs - lastAppendMs else Long.MAX_VALUE
        }
        lastAppendMs = if (append) nowMs else -1L
    }

    fun remainingMs(nowMs: Long, budgetMs: Int): Int {
        if (gapMs >= budgetMs) return 0
        return (budgetMs - (nowMs - pendingSinceMs)).coerceAtLeast(0L).toInt()
    }
}
