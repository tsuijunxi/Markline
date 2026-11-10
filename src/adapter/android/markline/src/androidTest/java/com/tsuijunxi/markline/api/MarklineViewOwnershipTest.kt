//
//  MarklineViewOwnershipTest.kt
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
import com.tsuijunxi.markline.native_.utils.screenDensity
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
        MarklineInitializer.init(application)
        val param = MarklineParam("finite platform layout",
            MLSize(Float.POSITIVE_INFINITY, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(Float.NaN, TypedValue.COMPLEX_UNIT_DIP))
        assertEquals(1.0, param.logicalMaxWidth(), 0.001)
        val document = MarklineEngine.buildDocument(param)
        assertNotNull(document)
        document ?: return

        instrumentation.runOnMainSync {
            val view = MarklineView(application)
            view.bindMarklineDocument(document)
            view.measure(0, 0)
            assertEquals(screenDensity.toDouble(), view.measuredWidth.toDouble(), 1.0)
            assertTrue(view.measuredHeight >= 0)
            view.release()
        }
        document.close()
    }

    @Test
    fun releaseClosesStreamDocumentsButKeepsDirectlyBoundDocumentsHostOwned() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val initialHandles = MarklineDocumentBuilder.activeNativeDocumentHandlesForTesting()
        val directDocument = buildDocument("direct")
        val streamDocument = buildDocument("stream")
        assertNotNull(directDocument)
        assertNotNull(streamDocument)
        directDocument ?: return
        streamDocument ?: return

        instrumentation.runOnMainSync {
            val view = MarklineView(application)
            view.bindMarklineDocument(directDocument)
            assertTrue(view.applyStreamUpdate(MarklineStreamUpdate(
                revision = 1L,
                status = MarklineStreamRenderStatus.PUBLISHED,
                final = false,
                document = streamDocument)))
            view.release()
        }

        assertEquals(initialHandles + 1, MarklineDocumentBuilder.activeNativeDocumentHandlesForTesting())
        directDocument.close()
        assertEquals(initialHandles, MarklineDocumentBuilder.activeNativeDocumentHandlesForTesting())
    }

    private fun buildDocument(content: String): MarklineDocument? = MarklineEngine.buildDocument(MarklineParam(
        content,
        MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
        MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
}
