package com.tsuijunxi.markline.api

import androidx.annotation.Keep

@Keep
enum class MarklineEventType {
    ACTIVATE,
    SELECTION
}

@Keep
enum class MarklineEventOrigin(val nativeValue: Int) {
    TOUCH(0),
    ACCESSIBILITY(1),
    PROGRAMMATIC(2);

    companion object {
        private val nativeValues = values()
        @JvmStatic fun fromNative(value: Int): MarklineEventOrigin = nativeValues.first { it.nativeValue == value }
    }
}

@Keep
enum class MarklineEventTargetRole(val nativeValue: Int) {
    NONE(0),
    LINK(1),
    IMAGE(2),
    TASK(3);

    companion object {
        private val nativeValues = values()
        @JvmStatic fun fromNative(value: Int): MarklineEventTargetRole = nativeValues.first { it.nativeValue == value }
    }
}

@Keep
enum class MarklineEventDisposition(val nativeValue: Int) {
    CONTINUE(0),
    PREVENT_DEFAULT(1),
    HANDLED(2);

    companion object {
        private val nativeValues = values()
        @JvmStatic fun fromNative(value: Int): MarklineEventDisposition = nativeValues.first { it.nativeValue == value }
    }
}

@Keep
enum class MarklineSelectionPhase(val nativeValue: Int) {
    START(0),
    CHANGE(1),
    END(2),
    CANCEL(3);

    companion object {
        private val nativeValues = values()
        @JvmStatic fun fromNative(value: Int): MarklineSelectionPhase = nativeValues.first { it.nativeValue == value }
    }
}

@Keep
enum class MarklineTextAffinity(val nativeValue: Int) {
    UPSTREAM(0),
    DOWNSTREAM(1);

    companion object {
        private val nativeValues = values()
        @JvmStatic fun fromNative(value: Int): MarklineTextAffinity = nativeValues.first { it.nativeValue == value }
    }
}

@Keep
enum class MarklineDefaultActionKind(val nativeValue: Int) {
    NONE(0),
    NAVIGATE_LINK(1),
    OPEN_IMAGE(2),
    TOGGLE_TASK(3);

    companion object {
        private val nativeValues = values()
        @JvmStatic fun fromNative(value: Int): MarklineDefaultActionKind = nativeValues.first { it.nativeValue == value }
    }
}

@Keep
enum class MarklineDefaultActionStatus(val nativeValue: Int) {
    READY(0),
    PREVENTED(1),
    HANDLED(2),
    UNSUPPORTED(3),
    STALE_GENERATION(4),
    INVALID_TARGET(5);

    companion object {
        private val nativeValues = values()
        @JvmStatic fun fromNative(value: Int): MarklineDefaultActionStatus = nativeValues.first { it.nativeValue == value }
    }
}

@Keep
data class MarklineEventPoint(val x: Float, val y: Float)

@Keep
data class MarklineEventTarget(
    val identifier: Int,
    val parentIdentifier: Int,
    val role: MarklineEventTargetRole,
    val sourceStart: Int,
    val sourceEnd: Int,
    val url: String?,
    val label: String?,
    val taskMark: String?
)

@Keep
open class MarklineEvent(val type: MarklineEventType, val sequence: Long, val documentGeneration: Long)

@Keep
class MarklineActivateEvent(
    sequence: Long,
    documentGeneration: Long,
    val origin: MarklineEventOrigin,
    val documentPoint: MarklineEventPoint,
    val target: MarklineEventTarget
) : MarklineEvent(MarklineEventType.ACTIVATE, sequence, documentGeneration)

@Keep
class MarklineSelectionEvent(
    sequence: Long,
    documentGeneration: Long,
    val origin: MarklineEventOrigin,
    val phase: MarklineSelectionPhase,
    val anchorPoint: MarklineEventPoint,
    val focusPoint: MarklineEventPoint,
    val sourceStart: Int,
    val sourceEnd: Int,
    val selectedText: String,
    val snapshot: MarklineSelectionSnapshot
) : MarklineEvent(MarklineEventType.SELECTION, sequence, documentGeneration)

@Keep
data class MarklineSelectionPosition(
    val sourceOffset: Int,
    val affinity: MarklineTextAffinity,
    val caretRect: MarklineSelectionRect,
    val blockContainerIdentifier: String,
    val rightToLeft: Boolean
)

@Keep
data class MarklineSelectionSnapshot(
    val sourceStart: Int,
    val sourceEnd: Int,
    val selectedText: String,
    val fragments: List<MarklineSelectionRect>,
    val startPosition: MarklineSelectionPosition,
    val endPosition: MarklineSelectionPosition,
    val backward: Boolean
)

@Keep
data class MarklineDefaultActionDecision(
    val status: MarklineDefaultActionStatus,
    val kind: MarklineDefaultActionKind,
    val target: MarklineEventTarget,
    val shouldExecute: Boolean
)
