package com.tsuijunxi.markline.native_.runtime

internal data class MarklinePlaybackFrame(var progress: Double = 0.0, val total: Double = 0.0,
    val height: Float = 0f, val sourceEnd: Int = 0, val complete: Boolean = true,
    val text: String = "", val clips: DoubleArray = doubleArrayOf(), val rowTop: Float = 0f, val nextProgress: Double = Double.POSITIVE_INFINITY)
