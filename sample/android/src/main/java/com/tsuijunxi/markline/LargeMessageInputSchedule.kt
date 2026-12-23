//
//  LargeMessageInputSchedule.kt
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.os.Build
import java.util.Locale

/** Sample input schedule. Preparation happens before the measured memory baseline. */
internal class LargeMessageInputSchedule(source: String, val spanMillis: Double = 38_000.0 * 0.95, chunkSize: Int = 64) {
    val chunks: List<String>
    init {
        require(spanMillis.isFinite() && spanMillis >= 0 && chunkSize > 0)
        val result = mutableListOf<String>()
        var start = 0
        fun boundary(end: Int) {
            if (end - start >= chunkSize) { result.add(source.substring(start, end)); start = end }
        }
        if (Build.VERSION.SDK_INT >= 24) {
            val iterator = android.icu.text.BreakIterator.getCharacterInstance(Locale.ROOT)
            iterator.setText(source); iterator.first()
            var end = iterator.next()
            while (end != android.icu.text.BreakIterator.DONE) { boundary(end); end = iterator.next() }
        } else {
            val iterator = java.text.BreakIterator.getCharacterInstance(Locale.ROOT)
            iterator.setText(source); iterator.first()
            var end = iterator.next()
            while (end != java.text.BreakIterator.DONE) { boundary(end); end = iterator.next() }
        }
        if (start < source.length) result.add(source.substring(start))
        chunks = result
    }
    val intervalMillis: Double get() = if (chunks.size > 1) spanMillis / (chunks.size - 1) else 0.0
    fun offsetMillis(index: Int): Double { require(index in chunks.indices); return index * intervalMillis }
}
