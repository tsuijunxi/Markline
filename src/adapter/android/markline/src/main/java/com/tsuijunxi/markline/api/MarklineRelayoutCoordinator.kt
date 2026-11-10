//
//  MarklineRelayoutCoordinator.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import androidx.annotation.Keep

/** Diagnostic lifecycle of a requested rebuild.
 * @property wireName Stable diagnostic state string. */
enum class MarklineRelayoutState(val wireName: String) {
    IDLE("idle"), SCHEDULED("scheduled"), BUILDING("building"), ADOPTED("adopted"),
    SUPERSEDED("superseded"), FAILED("failed"), CUSTOM_HANDLER_REQUIRED("custom-handler-required")
}

/**
 * Snapshot of asynchronous relayout scheduling/adoption counters.
 * @property schemaVersion Version of this diagnostic record's schema.
 * @property state Latest diagnostic relayout state.
 * @property generation Relayout request identity; independent of document generation.
 * @property widthBucket Diagnostic width category, not the exact requested width.
 * @property droppedBuilds Queued builds dropped before execution.
 * @property supersededBuilds Builds or requests counted as superseded.
 */
data class MarklineRelayoutTelemetry(
    val schemaVersion: String = "markline.android-relayout.v1",
    val state: String = MarklineRelayoutState.IDLE.wireName,
    val generation: Long = 0,
    val widthBucket: String = "unknown",
    val droppedBuilds: Long = 0,
    val supersededBuilds: Long = 0
)

/** Execution route chosen by relayout scheduling; NONE requires host attachment support. */
enum class MarklineRelayoutAction { DEFAULT_BUILD, HOST_HANDLER, NONE }
/**
 * One rebuild request and its selected execution route.
 * @property generation Relayout request identity; independent of document generation.
 * @property logicalWidth Requested width in logical units.
 * @property action Chosen rebuild route.
 */
data class MarklineRelayoutRequest(val generation: Long, val logicalWidth: Double, val action: MarklineRelayoutAction)

/** Serializes relayout version checks and records scheduling outcomes; it does not run builds itself. */
@Keep
class MarklineRelayoutCoordinator {
    private var generation = 0L
    private var telemetry = MarklineRelayoutTelemetry()

    /** Creates a new request in logical dp units; selects a host handler when one is supplied. */
    @Synchronized
    fun request(logicalWidth: Double, hasCustomViews: Boolean, hasHostHandler: Boolean): MarklineRelayoutRequest {
        ++generation
        val action = when {
            hasHostHandler -> MarklineRelayoutAction.HOST_HANDLER
            hasCustomViews -> MarklineRelayoutAction.NONE
            else -> MarklineRelayoutAction.DEFAULT_BUILD
        }
        publish(if (action == MarklineRelayoutAction.NONE) MarklineRelayoutState.CUSTOM_HANDLER_REQUIRED else MarklineRelayoutState.SCHEDULED, logicalWidth)
        return MarklineRelayoutRequest(generation, logicalWidth, action)
    }

    /** Marks a still-current request as building; false when a newer request superseded it. */
    @Synchronized
    fun markBuilding(request: MarklineRelayoutRequest): Boolean {
        if (request.generation != generation) return false
        publish(MarklineRelayoutState.BUILDING, request.logicalWidth)
        return true
    }

    /** Resolves adoption state after building; rejects superseded requests or changed view context. */
    @Synchronized
    fun complete(request: MarklineRelayoutRequest, contextCurrent: Boolean, succeeded: Boolean): MarklineRelayoutState {
        if (request.generation != generation) {
            telemetry = telemetry.copy(supersededBuilds = telemetry.supersededBuilds + 1)
            return MarklineRelayoutState.SUPERSEDED
        }
        val state = when {
            !contextCurrent -> MarklineRelayoutState.SUPERSEDED
            succeeded -> MarklineRelayoutState.ADOPTED
            else -> MarklineRelayoutState.FAILED
        }
        publish(state, request.logicalWidth)
        return state
    }

    /** Invalidates outstanding requests and returns the new scheduling generation. */
    @Synchronized
    fun detach(): Long {
        ++generation
        telemetry = telemetry.copy(supersededBuilds = telemetry.supersededBuilds + 1)
        publish(MarklineRelayoutState.SUPERSEDED, 0.0)
        return generation
    }

    /** Adds positive dropped-request counts without changing the current generation. */
    @Synchronized
    fun noteDropped(count: Int = 1) {
        if (count <= 0) return
        telemetry = telemetry.copy(droppedBuilds = telemetry.droppedBuilds + count)
    }

    /** Returns an immutable diagnostic snapshot under the coordinator lock. */
    @Synchronized fun snapshot(): MarklineRelayoutTelemetry = telemetry

    private fun publish(state: MarklineRelayoutState, logicalWidth: Double) {
        val widthBucket = when {
            !logicalWidth.isFinite() || logicalWidth <= 0 -> "unknown"
            logicalWidth < 320 -> "compact"
            logicalWidth < 600 -> "medium"
            logicalWidth < 960 -> "wide"
            else -> "extra-wide"
        }
        telemetry = telemetry.copy(state = state.wireName, generation = generation, widthBucket = widthBucket)
    }
}
