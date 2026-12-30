package com.tsuijunxi.markline.native_.graphic

import android.annotation.TargetApi
import android.graphics.Canvas
import android.graphics.Matrix
import android.graphics.Rect
import android.graphics.RenderNode
import com.tsuijunxi.markline.api.MarklineDocument
import kotlin.math.abs

/** Only the current visible foreground owns nodes. Never link to a previous frame. */
@TargetApi(29)
internal class GutterRecording {
    private class Page(val start: Int, val count: Int, val node: RenderNode, val clip: Rect)
    private var committed = emptyList<Page>()
    private var matrix = Matrix()
    private lateinit var ranges: IntArray

    fun bind(descriptors: IntArray) {
        ranges = descriptors
        // A second publication may arrive before draw. Drop invalid pages now,
        // since native comparisons only cover two adjacent documents.
        // Both sequences are in command order. A clipped frame may have
        // retained only a sparse subset, so compare offsets, never slot IDs.
        var offset = 0
        committed = committed.filter { page ->
            while (offset < ranges.size && ranges[offset] < page.start) offset += 4
            offset < ranges.size && ranges[offset] == page.start && ranges[offset + 1] == -page.count
        }
    }

    @Suppress("DEPRECATION")
    fun draw(host: Canvas, graphics: Graphics2D, document: MarklineDocument, index: Int): Boolean {
        val bounds = host.clipBounds
        val transform = host.matrix
        val compatible = transform == matrix
        val staged = ArrayList<Page>()
        var cursor = 0
        for (i in ranges.indices step 4) {
            if (ranges[i + 2] >= bounds.bottom || ranges[i + 3] <= bounds.top) continue
            val start = ranges[i]
            val count = abs(ranges[i + 1])
            // Record the entire ink extent of each visible page. The host
            // clips playback, so a partial page survives vertical scrolling.
            val pageClip = Rect(bounds.left, ranges[i + 2], bounds.right, ranges[i + 3])
            while (cursor < committed.size && committed[cursor].start < start) cursor++
            val prior = if (!compatible) null else committed.getOrNull(cursor)?.takeIf {
                it.start == start && it.count == count && it.clip == pageClip && it.node.hasDisplayList()
            }
            if (prior != null) {
                staged.add(prior)
            } else {
                val node = graphics.recordGutterPage(document, index, start, count, pageClip) ?: return false
                staged.add(Page(start, count, node, pageClip))
            }
        }
        // Nothing reaches the host until every page passed its paint transaction.
        val save = host.save()
        try {
            host.setMatrix(Matrix())
            for (page in staged) host.drawRenderNode(page.node)
        } finally {
            host.restoreToCount(save)
        }
        committed = staged
        matrix = transform
        return true
    }
}
