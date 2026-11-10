//
//  MarklineContentTypesTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import org.junit.Assert.*
import org.junit.Test

class MarklineContentTypesTest {
    @Test fun nativeCodesRoundTripWithoutUsingDeclarationOrder() {
        MarklineBlockContainerKind.values().reversed().forEach { assertEquals(it, MarklineBlockContainerKind.fromNative(it.nativeValue)) }
        MarklineAccessibilityRole.values().reversed().forEach { assertEquals(it, MarklineAccessibilityRole.fromNative(it.nativeValue)) }
        MarklineAccessibilityAction.values().reversed().forEach { assertEquals(it, MarklineAccessibilityAction.fromNative(it.nativeValue)) }
        MarklineEventOrigin.values().forEach { assertEquals(it, MarklineEventOrigin.fromNative(it.nativeValue)) }
        MarklineEventTargetRole.values().forEach { assertEquals(it, MarklineEventTargetRole.fromNative(it.nativeValue)) }
        MarklineEventDisposition.values().forEach { assertEquals(it, MarklineEventDisposition.fromNative(it.nativeValue)) }
        MarklineSelectionPhase.values().forEach { assertEquals(it, MarklineSelectionPhase.fromNative(it.nativeValue)) }
        MarklineTextAffinity.values().forEach { assertEquals(it, MarklineTextAffinity.fromNative(it.nativeValue)) }
        MarklineDefaultActionKind.values().forEach { assertEquals(it, MarklineDefaultActionKind.fromNative(it.nativeValue)) }
        MarklineDefaultActionStatus.values().forEach { assertEquals(it, MarklineDefaultActionStatus.fromNative(it.nativeValue)) }
        assertEquals(100, MarklineAccessibilityRole.BUTTON.nativeValue)
        assertEquals(100, MarklineAccessibilityAction.COPY_CODE.nativeValue)
        assertEquals(101, MarklineAccessibilityAction.RETRY_IMAGE.nativeValue)
        assertEquals(102, MarklineAccessibilityAction.TOGGLE_SUMMARY.nativeValue)
    }

    @Test fun onlyClickActionsGenerateClickNotifications() {
        assertFalse(MarklineAccessibilityAction.COPY.isClickAction)
        assertFalse(MarklineAccessibilityAction.INSPECT.isClickAction)
        MarklineAccessibilityAction.values().filter { it != MarklineAccessibilityAction.COPY && it != MarklineAccessibilityAction.INSPECT }
            .forEach { assertTrue(it.isClickAction) }
    }

    @Test(expected = NoSuchElementException::class)
    fun unknownNativeActionsAreNotSilentlyActivated() {
        MarklineAccessibilityAction.fromNative(-1)
    }
}
