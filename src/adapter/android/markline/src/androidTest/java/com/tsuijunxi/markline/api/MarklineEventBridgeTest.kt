//
//  MarklineEventBridgeTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklineEventBridgeTest {
    @Test fun queryMetadataPreservesEnumTypesAcrossJni() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val source = "# Heading\n\n[Open](https://example.com)\n\n- [x] done\n\n```cpp\nint value;\n```\n\n| A | B |\n| - | - |\n| 1 | 2 |"
        val document = MarklineEngine.buildDocument(MarklineParam(source, MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return
        try {
            val nodes = document.getAccessibilityNodes()
            val linkNode = nodes.first { it.role == MarklineAccessibilityRole.LINK }
            assertTrue(linkNode.actions.contains(MarklineAccessibilityAction.ACTIVATE))
            assertTrue(nodes.any { it.role == MarklineAccessibilityRole.TASK && it.actions.contains(MarklineAccessibilityAction.TOGGLE) })
            assertTrue(nodes.any { it.role == MarklineAccessibilityRole.HEADING })
            assertEquals(setOf(MarklineBlockContainerKind.CODE_BLOCK, MarklineBlockContainerKind.TABLE), document.getBlockContainers().map { it.kind }.toSet())
            val link = findActivateEvent(document, MarklineEventTargetRole.LINK)!!
            val info = document.getAreaInfo(link.documentPoint.x, link.documentPoint.y)!!
            assertEquals(MarklineEventTargetRole.LINK, info["role"])
            assertEquals(MarklineDefaultActionStatus.READY, info["defaultActionStatus"])
            assertFalse(info.containsKey("type"))
            MarklineEventOrigin.values().forEach { origin ->
                assertEquals(origin, document.createActivateEventForTarget(link.target.identifier, origin)?.origin)
            }
        } finally {
            document.close()
        }
    }

    private fun findActivateEvent(document: MarklineDocument, role: MarklineEventTargetRole): MarklineActivateEvent? {
        for (y in 0 until document.getHeight()) {
            for (x in 0 until document.getWidth()) {
                val event = document.createActivateEvent(x.toFloat(), y.toFloat())
                if (event?.target?.role == role) return event
            }
        }
        return null
    }

    @Test
    fun nativeEventsRoundTripAsTypedObjects() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val markdown = "[Open](https://example.com)\n\n- [x] done"
        val document = MarklineEngine.buildDocument(MarklineParam(markdown, MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return

        val link = findActivateEvent(document, MarklineEventTargetRole.LINK)
        val task = findActivateEvent(document, MarklineEventTargetRole.TASK)
        assertNotNull(link)
        assertNotNull(task)
        link ?: return
        task ?: return
        assertEquals(MarklineEventType.ACTIVATE, link.type)
        assertEquals("https://example.com", link.target.url)
        assertEquals("x", task.target.taskMark)

        val ready = document.completeActivateEvent(link, MarklineEventDisposition.CONTINUE)
        assertNotNull(ready)
        assertEquals(MarklineDefaultActionStatus.READY, ready?.status)
        assertEquals(MarklineDefaultActionKind.NAVIGATE_LINK, ready?.kind)
        assertTrue(ready?.shouldExecute == true)
        val prevented = document.completeActivateEvent(link, MarklineEventDisposition.PREVENT_DEFAULT)
        assertEquals(MarklineDefaultActionStatus.PREVENTED, prevented?.status)
        assertFalse(prevented?.shouldExecute ?: true)
        val handled = document.completeActivateEvent(link, MarklineEventDisposition.HANDLED)
        assertEquals(MarklineDefaultActionStatus.HANDLED, handled?.status)
        assertFalse(handled?.shouldExecute ?: true)
        val stale = MarklineActivateEvent(link.sequence, link.documentGeneration + 1, link.origin, link.documentPoint, link.target)
        assertEquals(MarklineDefaultActionStatus.STALE_GENERATION, document.completeActivateEvent(stale, MarklineEventDisposition.CONTINUE)?.status)

        val accessibility = document.createActivateEventForTarget(link.target.identifier, MarklineEventOrigin.ACCESSIBILITY)
        assertEquals(MarklineEventOrigin.ACCESSIBILITY, accessibility?.origin)
        val accessibilityLink = document.getAccessibilityNodes().firstOrNull { it.role == MarklineAccessibilityRole.LINK && it.targetIdentifier >= 0 }
        assertNotNull(accessibilityLink)
        assertEquals(link.target.identifier, accessibilityLink?.targetIdentifier)
        assertEquals(MarklineEventOrigin.ACCESSIBILITY,
            accessibilityLink?.let { document.createActivateEventForTarget(it.targetIdentifier, MarklineEventOrigin.ACCESSIBILITY)?.origin })
        val selection = document.createSelectionEvent(link.documentPoint.x, link.documentPoint.y, link.documentPoint.x, link.documentPoint.y, MarklineSelectionPhase.START)
        assertEquals(MarklineEventType.SELECTION, selection?.type)
        assertEquals(MarklineSelectionPhase.START, selection?.phase)
        assertTrue(selection?.snapshot?.fragments?.isNotEmpty() == true)
        assertTrue(selection?.snapshot?.startPosition?.sourceOffset ?: -1 >= 0)
        assertEquals(selection?.selectedText, selection?.snapshot?.selectedText)
        selection ?: return
        val changed = document.createSelectionEvent(selection.anchorPoint.x, selection.anchorPoint.y, selection.focusPoint.x + 20f, selection.focusPoint.y, MarklineSelectionPhase.CHANGE)
        assertEquals(MarklineSelectionPhase.CHANGE, changed?.phase)
        changed ?: return
        val ended = document.createSelectionEvent(changed.anchorPoint.x, changed.anchorPoint.y, changed.focusPoint.x, changed.focusPoint.y, MarklineSelectionPhase.END)
        assertEquals(MarklineSelectionPhase.END, ended?.phase)
        val cancelled = document.createSelectionEvent(changed.anchorPoint.x, changed.anchorPoint.y, changed.focusPoint.x, changed.focusPoint.y, MarklineSelectionPhase.CANCEL)
        assertEquals(MarklineSelectionPhase.CANCEL, cancelled?.phase)
        assertEquals(null, document.createSelectionEvent(changed.anchorPoint.x, changed.anchorPoint.y, changed.focusPoint.x, changed.focusPoint.y, MarklineSelectionPhase.CHANGE))
        document.close()
    }

    @Test
    fun styledLinksRemainInteractiveAcrossSemanticNesting() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val cases = listOf(
            "**[bold link](https://example.com/bold)**" to "https://example.com/bold",
            "*[italic link](https://example.com/italic)*" to "https://example.com/italic",
            "[***deep link***](https://example.com/deep)" to "https://example.com/deep"
        )

        cases.forEach { (markdown, expectedUrl) ->
            val document = MarklineEngine.buildDocument(MarklineParam(markdown, MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
            assertNotNull(document)
            document ?: return@forEach
            val event = findActivateEvent(document, MarklineEventTargetRole.LINK)
            assertNotNull("missing link event for $markdown", event)
            assertEquals(expectedUrl, event?.target?.url)
            assertEquals(MarklineDefaultActionKind.NAVIGATE_LINK, event?.let { document.completeActivateEvent(it, MarklineEventDisposition.CONTINUE)?.kind })
            document.close()
        }
    }

    @Test
    fun nestedRtlLinkAndSelectionUseTheSharedInteractionModel() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val markdown = "بداية **[رابط عربي](https://example.com/rtl)** نهاية"
        val document = MarklineEngine.buildDocument(MarklineParam(markdown, MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(18f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return

        val link = findActivateEvent(document, MarklineEventTargetRole.LINK)
        assertNotNull(link)
        link ?: return
        assertEquals("https://example.com/rtl", link.target.url)
        val selection = document.createSelectionEvent(
            link.documentPoint.x, link.documentPoint.y,
            link.documentPoint.x + 24f, link.documentPoint.y,
            MarklineSelectionPhase.START)
        assertNotNull(selection)
        selection ?: return
        assertTrue(selection.selectedText.isNotEmpty())
        assertTrue(selection.snapshot.startPosition.rightToLeft || selection.snapshot.endPosition.rightToLeft)
        assertTrue(selection.sourceStart >= 0)
        assertTrue(selection.sourceEnd > selection.sourceStart)
        document.close()
    }
}
