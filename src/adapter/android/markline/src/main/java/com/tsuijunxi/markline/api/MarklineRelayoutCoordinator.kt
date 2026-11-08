package com.tsuijunxi.markline.api

import androidx.annotation.Keep

enum class MarklineRelayoutState(val wireName: String) {
    IDLE("idle"), SCHEDULED("scheduled"), BUILDING("building"), ADOPTED("adopted"),
    SUPERSEDED("superseded"), FAILED("failed"), CUSTOM_HANDLER_REQUIRED("custom-handler-required")
}

data class MarklineRelayoutTelemetry(
    val schemaVersion: String = "markline.android-relayout.v1",
    val state: String = MarklineRelayoutState.IDLE.wireName,
    val generation: Long = 0,
    val widthBucket: String = "unknown",
    val droppedBuilds: Long = 0,
    val supersededBuilds: Long = 0
)

enum class MarklineRelayoutAction { DEFAULT_BUILD, HOST_HANDLER, NONE }
data class MarklineRelayoutRequest(val generation: Long, val logicalWidth: Double, val action: MarklineRelayoutAction)

@Keep
class MarklineRelayoutCoordinator {
    private var generation = 0L
    private var telemetry = MarklineRelayoutTelemetry()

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

    @Synchronized
    fun markBuilding(request: MarklineRelayoutRequest): Boolean {
        if (request.generation != generation) return false
        publish(MarklineRelayoutState.BUILDING, request.logicalWidth)
        return true
    }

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

    @Synchronized
    fun detach(): Long {
        ++generation
        telemetry = telemetry.copy(supersededBuilds = telemetry.supersededBuilds + 1)
        publish(MarklineRelayoutState.SUPERSEDED, 0.0)
        return generation
    }

    @Synchronized
    fun noteDropped(count: Int = 1) {
        if (count <= 0) return
        telemetry = telemetry.copy(droppedBuilds = telemetry.droppedBuilds + count)
    }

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
