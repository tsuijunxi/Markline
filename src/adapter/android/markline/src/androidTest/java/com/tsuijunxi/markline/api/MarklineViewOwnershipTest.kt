//
//  MarklineViewOwnershipTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.runtime.DocumentBuildSession

import android.app.Application
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.assertFalse
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklineViewOwnershipTest {
    @Test
    fun invalidPublicWidthProducesFiniteBoundedViewMeasurement() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val param = MarklineParam("finite platform layout",
            MLSize(Float.POSITIVE_INFINITY, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(Float.NaN, TypedValue.COMPLEX_UNIT_DIP))
        assertEquals(1.0, param.logicalMaxWidth(), 0.001)
        val document = MarklineEngine.buildDocument(param)
        assertNotNull(document)
        document ?: return

        instrumentation.runOnMainSync {
            val view = MarklineView(application)
            view.mountDocument(document)
            view.measure(0, 0)
            assertEquals(screenDensity.toDouble(), view.measuredWidth.toDouble(), 1.0)
            assertTrue(view.measuredHeight >= 0)
            view.release()
        }
        document.close()
    }

    @Test
    fun releaseClosesStreamDocumentsButLeavesInternalHostMountOwnedByItsContainer() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val initialHandles = DocumentBuildSession.activeNativeDocumentHandlesForTesting()
        val directDocument = buildDocument("direct")
        val streamDocument = buildDocument("stream")
        assertNotNull(directDocument)
        assertNotNull(streamDocument)
        directDocument ?: return
        streamDocument ?: return

        instrumentation.runOnMainSync {
            val view = MarklineView(application)
            view.mountDocument(directDocument)
            assertTrue(view.applyStreamUpdate(MarklineStreamUpdate(
                revision = 1L,
                status = MarklineStreamRenderStatus.PUBLISHED,
                final = false,
                document = streamDocument)))
            view.release()
        }

        assertEquals(initialHandles + 1, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
        directDocument.close()
        assertEquals(initialHandles, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
    }

    @Test
    fun adoptionClosesReplacedDocumentsAndRetainsOwnershipOnRebind() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val initial = DocumentBuildSession.activeNativeDocumentHandlesForTesting()
        val first = requireNotNull(buildDocument("first"))
        val second = requireNotNull(buildDocument("second"))
        try {
            instrumentation.runOnMainSync {
                val view = MarklineView(application)
                try {
                    assertTrue(view.adoptDocument(first))
                    assertTrue(view.adoptDocument(second))
                    assertEquals(0, first.getWidth())
                    assertTrue(view.adoptDocument(second))
                    assertTrue(second.getWidth() > 0)
                } finally { view.release() }
                assertEquals(0, second.getWidth())
            }
        } finally { first.close(); second.close() }
        assertEquals(initial, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
    }

    @Test
    fun rejectedAdoptionLeavesTheDocumentOwnedByCaller() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val initial = DocumentBuildSession.activeNativeDocumentHandlesForTesting()
        val document = requireNotNull(buildDocument("rejected"))
        lateinit var view: MarklineView
        instrumentation.runOnMainSync { view = MarklineView(application) }
        try {
            assertFalse(view.adoptDocument(document))
            assertTrue(document.getWidth() > 0)
            document.close()
            instrumentation.runOnMainSync { assertFalse(view.adoptDocument(document)) }
        } finally {
            instrumentation.runOnMainSync { view.release() }
            document.close()
        }
        assertEquals(initial, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
    }

    @Test
    fun parameterCopiesPreserveFactoriesAndResetOnlyNewContentsBoundary() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val style = MarklineConfig.snapshot()
        val custom = testHostedElement({ CustomElementSize(12.0, 10.0, 2.0) },
            { context, _, _, _, _ -> android.view.View(context) })
        val original = MarklineParam("source", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(19f, TypedValue.COMPLEX_UNIT_SP), fontName = "sans", fontStyle = 2,
            lineHeightMultiple = 0.5, alignment = TexAlignment.RIGHT, foregroundColor = 0xff112233.toInt(),
            backgroundColor = 0xffeeeeee.toInt(), enableSemanticContentRightToLeft = true,
            layoutStyle = style, customElements = elements(mapOf("badge" to custom)))
        original.presentationSourceEnd = 4L
        val widthCopy = original.withMaxWidth(MLSize(420f, TypedValue.COMPLEX_UNIT_DIP))
        val styleCopy = widthCopy.withLayoutStyle(style)
        for (copy in listOf(widthCopy, styleCopy, original.withContent("new"))) {
            assertEquals(original.fontSize, copy.fontSize)
            assertEquals(original.fontName, copy.fontName)
            assertEquals(original.fontStyle, copy.fontStyle)
            assertEquals(original.lineHeightMultiple, copy.lineHeightMultiple, 0.0)
            assertEquals(original.alignment, copy.alignment)
            assertEquals(original.foregroundColor, copy.foregroundColor)
            assertEquals(original.backgroundColor, copy.backgroundColor)
            assertTrue(copy.enableSemanticContentRightToLeft)
            assertTrue(copy.customProvider("badge") === custom)
            assertTrue(copy.layoutStyle === style)
        }
        assertEquals(420.0, widthCopy.logicalMaxWidth(), 0.0)
        assertEquals(4L, styleCopy.presentationSourceEnd)
        assertEquals(-1L, original.withContent("new").presentationSourceEnd)
        assertEquals(4L, original.presentationSourceEnd)
    }

    @Test
    fun retainedDocumentsSharePublicationAndCloseIndependently() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val initial = DocumentBuildSession.activeNativeDocumentHandlesForTesting()
        val source = requireNotNull(buildDocument("shared **publication**"))
        val first = source.retain()
        val second = source.retain()
        val generation = source.getDocumentGeneration()
        val width = source.getWidth()
        assertEquals(initial + 3, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
        try {
            assertEquals(generation, first.getDocumentGeneration())
            assertEquals(generation, second.getDocumentGeneration())
            source.close()
            instrumentation.runOnMainSync {
                val firstView = MarklineView(application)
                val secondView = MarklineView(application)
                try {
                    assertTrue(firstView.adoptDocument(first))
                    assertTrue(secondView.adoptDocument(second))
                    firstView.release()
                    assertEquals(0, first.getWidth())
                    assertEquals(width, second.getWidth())
                    assertTrue(second.getRawContent().orEmpty().contains("publication"))
                } finally { firstView.release(); secondView.release() }
            }
        } finally { source.close(); first.close(); second.close() }
        assertEquals(initial, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
        var rejected = false
        try { source.retain() } catch (_: IllegalStateException) { rejected = true }
        assertTrue("A closed source cannot produce another native reference", rejected)
        assertEquals(initial, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
    }

    private fun buildDocument(content: String): MarklineDocument? = MarklineEngine.buildDocument(MarklineParam(
        content,
        MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
        MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
}
