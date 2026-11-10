//
//  AndroidRetainedGlyphFontRegistry.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import androidx.annotation.Keep

@Keep
class AndroidRetainedGlyphFontRegistry : AndroidRetainedGlyphCanvasBackend.FontResolver {
    private data class Snapshot(val generation: Long, val fonts: Map<String, Any>)

    @Volatile
    private var snapshot = Snapshot(0, emptyMap())

    @Synchronized
    fun publish(generation: Long, fonts: Map<String, Any>): Boolean {
        if (generation <= snapshot.generation || generation <= 0 ||
            fonts.keys.any { it.isBlank() }) return false
        snapshot = Snapshot(generation, HashMap(fonts))
        return true
    }

    override fun resolve(stableFontId: String, fontGeneration: Long): Any? {
        val retained = snapshot
        if (fontGeneration != retained.generation) return null
        return retained.fonts[stableFontId]
    }

    fun generation(): Long = snapshot.generation

    fun size(): Int = snapshot.fonts.size
}
