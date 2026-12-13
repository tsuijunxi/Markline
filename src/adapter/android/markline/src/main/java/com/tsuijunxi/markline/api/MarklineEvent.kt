//
//  MarklineEvent.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import androidx.annotation.Keep

/** Event categories delivered to a MarklineViewListener. */
@Keep
enum class MarklineEventType {
    ACTIVATE,
    SELECTION
}

/** Input source. Native codes are explicit and independent of declaration order.
 * @property nativeValue Stable C++/JNI enum code. */
@Keep
enum class MarklineEventOrigin(val nativeValue: Int) {
    TOUCH(0),
    ACCESSIBILITY(1),
    PROGRAMMATIC(2);

    companion object {
        private val nativeValues = values()
        /** Resolves a native enum code; throws NoSuchElementException for an unknown code. */
        @JvmStatic fun fromNative(value: Int): MarklineEventOrigin = nativeValues.first { it.nativeValue == value }
    }
}

/** Semantic interaction roles used for default-action lookup.
 * @property nativeValue Stable C++/JNI enum code. */
@Keep
enum class MarklineEventTargetRole(val nativeValue: Int) {
    NONE(0),
    LINK(1),
    IMAGE(2),
    TASK(3);

    companion object {
        private val nativeValues = values()
        /** Resolves a native enum code; throws NoSuchElementException for an unknown code. */
        @JvmStatic fun fromNative(value: Int): MarklineEventTargetRole = nativeValues.first { it.nativeValue == value }
    }
}

/** CONTINUE permits default resolution; PREVENT_DEFAULT blocks it; HANDLED records host handling.
 * @property nativeValue Stable C++/JNI enum code. */
@Keep
enum class MarklineEventDisposition(val nativeValue: Int) {
    CONTINUE(0),
    PREVENT_DEFAULT(1),
    HANDLED(2);

    companion object {
        private val nativeValues = values()
        /** Resolves a native enum code; throws NoSuchElementException for an unknown code. */
        @JvmStatic fun fromNative(value: Int): MarklineEventDisposition = nativeValues.first { it.nativeValue == value }
    }
}

/** Selection gesture lifecycle: START, CHANGE, END or CANCEL.
 * @property nativeValue Stable C++/JNI enum code. */
@Keep
enum class MarklineSelectionPhase(val nativeValue: Int) {
    START(0),
    CHANGE(1),
    END(2),
    CANCEL(3);

    companion object {
        private val nativeValues = values()
        /** Resolves a native enum code; throws NoSuchElementException for an unknown code. */
        @JvmStatic fun fromNative(value: Int): MarklineSelectionPhase = nativeValues.first { it.nativeValue == value }
    }
}

/** Adjacent text side followed at an ambiguous caret boundary.
 * @property nativeValue Stable C++/JNI enum code. */
@Keep
enum class MarklineTextAffinity(val nativeValue: Int) {
    UPSTREAM(0),
    DOWNSTREAM(1);

    companion object {
        private val nativeValues = values()
        /** Resolves a native enum code; throws NoSuchElementException for an unknown code. */
        @JvmStatic fun fromNative(value: Int): MarklineTextAffinity = nativeValues.first { it.nativeValue == value }
    }
}

/** Action proposed to the host; NONE has no executable default action.
 * @property nativeValue Stable C++/JNI enum code. */
@Keep
enum class MarklineDefaultActionKind(val nativeValue: Int) {
    NONE(0),
    NAVIGATE_LINK(1),
    OPEN_IMAGE(2),
    TOGGLE_TASK(3);

    companion object {
        private val nativeValues = values()
        /** Resolves a native enum code; throws NoSuchElementException for an unknown code. */
        @JvmStatic fun fromNative(value: Int): MarklineDefaultActionKind = nativeValues.first { it.nativeValue == value }
    }
}

/** Whether a proposed action is ready, blocked, unsupported or tied to stale/invalid content.
 * @property nativeValue Stable C++/JNI enum code. */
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
        /** Resolves a native enum code; throws NoSuchElementException for an unknown code. */
        @JvmStatic fun fromNative(value: Int): MarklineDefaultActionStatus = nativeValues.first { it.nativeValue == value }
    }
}

/**
 * Document-local event position; both axes use logical dp units.
 * @property x Horizontal origin in document logical units (dp).
 * @property y Vertical origin in document logical units (dp).
 */
@Keep
data class MarklineEventPoint(val x: Float, val y: Float)

/**
 * Immutable semantic target from one document generation.
 * @property identifier Lookup identifier within the associated document publication.
 * @property parentIdentifier Identifier of the parent interaction target.
 * @property role Semantic role used by event or accessibility handling.
 * @property sourceStart Inclusive UTF-8 source byte offset; -1 when unavailable.
 * @property sourceEnd Exclusive UTF-8 source byte offset; -1 when unavailable.
 * @property url Link or image address, when applicable.
 * @property label Visible or alternative text, when available.
 * @property taskMark Source task marker, or null for non-task targets.
 */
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

/**
 * Base event identity; geometry and targets must come from this generation.
 * @property type Event category.
 * @property sequence Event sequence number; independent of stream revisions.
 * @property documentGeneration Layout publication identity used to reject stale interactions.
 */
@Keep
open class MarklineEvent(val type: MarklineEventType, val sequence: Long, val documentGeneration: Long)

/**
 * Activation request resolved from one publication; no default action has executed yet.
 * @property origin Touch, accessibility or programmatic input source.
 * @property documentPoint Activation point in document-local logical coordinates.
 * @property target Resolved semantic interaction target.
 */
@Keep
class MarklineActivateEvent(
    sequence: Long,
    documentGeneration: Long,
    val origin: MarklineEventOrigin,
    val documentPoint: MarklineEventPoint,
    val target: MarklineEventTarget
) : MarklineEvent(MarklineEventType.ACTIVATE, sequence, documentGeneration)

/**
 * Selection update, including its logical text and visual geometry.
 * @property origin Touch, accessibility or programmatic input source.
 * @property phase Selection gesture phase.
 * @property anchorPoint Fixed drag anchor in document-local logical coordinates.
 * @property focusPoint Moving drag endpoint in document-local logical coordinates.
 * @property sourceStart Inclusive UTF-8 source byte offset; -1 when unavailable.
 * @property sourceEnd Exclusive UTF-8 source byte offset; -1 when unavailable.
 * @property selectedText Selected visible text in logical source order, excluding Markdown delimiters.
 * @property snapshot Selection text and geometry from the same publication.
 */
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

/**
 * A source caret and its visual location in the associated publication.
 * @property sourceOffset Caret offset in UTF-8 source bytes, not a Kotlin String index.
 * @property affinity Text side followed by the caret at a shared boundary.
 * @property caretRect Caret geometry in document logical coordinates.
 * @property blockContainerIdentifier Owning overflow host identifier; empty or null for main-document content.
 * @property rightToLeft Whether text at this position runs right to left.
 */
@Keep
data class MarklineSelectionPosition @JvmOverloads constructor(
    val sourceOffset: Int,
    val affinity: MarklineTextAffinity,
    val caretRect: MarklineSelectionRect,
    val blockContainerIdentifier: String,
    val rightToLeft: Boolean,
    /** Empty for outer source; otherwise the document-qualified business region identity. */
    val sourceRegionIdentifier: String = "",
    /** UTF-8 byte offset within that region, or -1 for outer source. sourceOffset anchors its owner. */
    val sourceRegionOffset: Int = -1
)

/**
 * Immutable selection/search match. Source offsets use UTF-8 bytes; geometry uses logical dp.
 * @property sourceStart Inclusive UTF-8 source byte offset; -1 when unavailable.
 * @property sourceEnd Exclusive UTF-8 source byte offset; -1 when unavailable.
 * @property selectedText Selected visible text in logical source order, excluding Markdown delimiters.
 * @property fragments Visual selection regions; may be disjoint for mixed-direction text.
 * @property startPosition Logical start caret, independent of drag direction.
 * @property endPosition Logical end caret, independent of drag direction.
 * @property backward Whether focus precedes anchor in logical source order.
 */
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

/**
 * Resolved action proposal for the host to execute only when allowed.
 * @property status Outcome of publication or default-action resolution.
 * @property kind Container or action kind.
 * @property target Resolved semantic interaction target.
 * @property shouldExecute Whether the host may perform the action; creating this result does not execute it.
 */
@Keep
data class MarklineDefaultActionDecision(
    val status: MarklineDefaultActionStatus,
    val kind: MarklineDefaultActionKind,
    val target: MarklineEventTarget,
    val shouldExecute: Boolean
)
