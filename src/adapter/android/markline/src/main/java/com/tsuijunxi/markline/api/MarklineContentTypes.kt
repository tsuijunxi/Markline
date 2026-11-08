package com.tsuijunxi.markline.api

import androidx.annotation.Keep

// These values are shared with the C++ enums, independent of declaration order.
@Keep
enum class MarklineBlockContainerKind(val nativeValue: Int) {
    NONE(0), CODE_BLOCK(1), TABLE(2);

    companion object {
        private val nativeValues = values()
        @JvmStatic fun fromNative(value: Int): MarklineBlockContainerKind = nativeValues.first { it.nativeValue == value }
    }
}

@Keep
enum class MarklineAccessibilityRole(val nativeValue: Int) {
    UNKNOWN(0), CONTAINER(1), PARAGRAPH(2), LINE(3), TEXT(4), LINK(5), IMAGE(6), TASK(7),
    CODE(8), LIST(9), QUOTE(10), TABLE(11), TABLE_CELL(12), RULE(13), CUSTOM_VIEW(14), HEADING(15),
    BUTTON(100);

    companion object {
        private val nativeValues = values()
        @JvmStatic fun fromNative(value: Int): MarklineAccessibilityRole = nativeValues.first { it.nativeValue == value }
    }
}

@Keep
enum class MarklineAccessibilityAction(val nativeValue: Int) {
    ACTIVATE(0), OPEN(1), TOGGLE(2), COPY(3), INSPECT(4),
    COPY_CODE(100), RETRY_IMAGE(101), TOGGLE_SUMMARY(102);

    internal val isClickAction: Boolean get() = this != COPY && this != INSPECT

    companion object {
        private val nativeValues = values()
        @JvmStatic fun fromNative(value: Int): MarklineAccessibilityAction = nativeValues.first { it.nativeValue == value }
    }
}
