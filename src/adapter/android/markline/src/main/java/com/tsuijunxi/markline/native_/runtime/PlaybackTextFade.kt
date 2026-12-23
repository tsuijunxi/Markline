package com.tsuijunxi.markline.native_.runtime

/** View-owned active-time clock. Only currently fading source ranges are retained. */
internal class PlaybackTextFade {
    private data class Entry(var start: Int, var end: Int, var block: String, val began: Double)
    private val entries = mutableListOf<Entry>()
    private var clock = 0.0
    private var frontier = 0
    private var duration = 0.3
    val active: Boolean get() = entries.isNotEmpty()
    val querySource: Int get() = entries.fold(frontier) { source, entry -> minOf(source, entry.start) }
    fun reset(visibleSource: Int = 0) { entries.clear(); frontier = visibleSource; clock = 0.0 }
    fun advance(elapsed: Double) { if (elapsed.isFinite() && elapsed > 0) clock += elapsed }
    fun observe(frame: MarklinePlaybackFrame, enabled: Boolean, seconds: Double) {
        duration = if (seconds.isFinite() && seconds > 0) seconds else 0.0
        if (!enabled || duration == 0.0) entries.clear()
        else {
            entries.removeAll { clock - it.began >= duration }
            for (offset in 0 until frame.visualUnits.size step 8) {
                val start = frame.visualUnits[offset + 4].toInt()
                val end = frame.visualUnits[offset + 5].toInt()
                val block = frame.visualBlockContainerIds.getOrElse(offset / 8) { "" }
                if (start < 0 || end <= start) continue
                if (entries.none { it.start == start && it.end == end && it.block == block } && end > frontier && start >= frontier)
                    entries.add(Entry(start, end, block, clock))
            }
        }
        frontier = maxOf(frontier, frame.sourceEnd)
    }
    fun opacity(block: String = ""): DoubleArray? {
        val matching = entries.filter { it.block == block }
        if (matching.isEmpty()) return null
        return DoubleArray(matching.size * 3).also { values -> matching.forEachIndexed { index, entry ->
            values[index * 3] = entry.start.toDouble()
            values[index * 3 + 1] = entry.end.toDouble()
            values[index * 3 + 2] = ((clock - entry.began) / duration).coerceIn(0.0, 1.0)
        } }
    }
}
