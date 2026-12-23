//
//  MarklinePlaybackFrame.kt
//  Markline
//
//  Created by tsuijunxi on 12/16/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.runtime

internal data class MarklinePlaybackFrame(var progress: Double = 0.0, val total: Double = 0.0,
    val height: Float = 0f, val sourceEnd: Int = 0, val complete: Boolean = true,
    val text: String = "", val clips: DoubleArray = doubleArrayOf(), val rowTop: Float = 0f, val nextProgress: Double = Double.POSITIVE_INFINITY,
    val activeBlockContainerId: String = "", val chromeClips: DoubleArray = doubleArrayOf(),
    val hasTrailingCaret: Boolean = false, val trailingCaret: DoubleArray = doubleArrayOf(),
    val trailingBlockContainerId: String = "", val visualUnits: DoubleArray = doubleArrayOf(),
    val visualBlockContainerIds: List<String> = emptyList())

// Must match the shared C++ BlockPaintLayer values at the JNI boundary.
internal enum class BlockPaintLayer(val nativeValue: Int) {
    Complete(0), Background(1), Foreground(2)
}
