//
//  CustomViewMeasureContext.kt
//  Markline
//
//  Created by tsuijunxi on 12/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

/**
 * Immutable build-thread constraints in dp. A non-positive maximum is unconstrained.
 * fontStyle uses the same FontStyle bit mask as MarklineParam.
 */
data class CustomViewMeasureContext(
    val minWidth: Double, val maxWidth: Double,
    val minHeight: Double, val maxHeight: Double,
    val fontName: String, val fontSize: Double, val fontStyle: Int
)

/**
 * Return deterministic dimensions for these inputs; identical measurements may be cached.
 * Runs on the build thread and may run concurrently for separate documents. No Android View access.
 */
typealias CustomViewMeasure = (Map<String, String>, CustomViewMeasureContext) -> CustomViewSize
