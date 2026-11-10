//
//  MarklineEngineLifecycleStressTest.kt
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
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklineEngineLifecycleStressTest {
    @Test
    fun repeatedInitIsIdempotentAndKeepsPublishedHandlesAlive() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val document = MarklineEngine.buildDocument(MarklineParam("# still alive", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        val widthBefore = document!!.getWidth()

        MarklineInitializer.init(application)
        MarklineEngine.init()

        assertTrue(MarklineEngine.isInitialized)
        assertEquals(widthBefore, document.getWidth())
        document.close()
        MarklineEngine.release()
        MarklineEngine.release()
    }

    @Test
    fun canParseReleasesItsTemporaryDocument() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        MarklineEngine.init()
        val liveBefore = MarklineEngine.nativeHandleTelemetry().document.live
        repeat(16) { assertTrue(MarklineEngine.canParse("**parse** $it")) }
        assertEquals(liveBefore, MarklineEngine.nativeHandleTelemetry().document.live)
        MarklineEngine.release()
    }

    @Test
    fun canParseUsesParserWithoutAllocatingNativeRenderHandles() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        MarklineEngine.init()
        val before = MarklineEngine.nativeHandleTelemetry()

        assertTrue(MarklineEngine.canParse("# Parser only\n\n**bold** and [link](https://example.com)"))

        val after = MarklineEngine.nativeHandleTelemetry()
        assertEquals(before.builder.live, after.builder.live)
        assertEquals(before.document.live, after.document.live)
        assertEquals(before.customGenerator.live, after.customGenerator.live)
        assertEquals(before.stream.live, after.stream.live)
        MarklineEngine.release()
    }

    @Test
    fun emptyMarkdownBuildsAValidZeroHeightDocument() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        MarklineEngine.init()

        assertTrue(MarklineEngine.canParse(""))
        val document = MarklineEngine.buildDocument(MarklineParam("", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        assertTrue(document!!.getWidth() > 0)
        assertEquals(0, document.getHeight())
        document.close()
        MarklineEngine.release()
    }

    @Test
    fun repeatedInitBuildReleaseInvalidatesOldHandlesAndRecovers() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        repeat(32) { generation ->
            MarklineEngine.init()
            val document = MarklineDocumentBuilder(MarklineParam(
                "# lifecycle $generation",
                MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
                MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))).build()
            assertNotNull(document)
            assertTrue(document!!.getWidth() > 0)
            MarklineEngine.release()
            assertEquals(0, document.getWidth())
            document.close()
            val telemetry = MarklineEngine.nativeHandleTelemetry()
            assertEquals(0L, telemetry.builder.live)
            assertEquals(0L, telemetry.document.live)
            assertEquals(0L, telemetry.customGenerator.live)
        }
        MarklineEngine.init()
        val recovered = MarklineEngine.buildDocument(MarklineParam(
            "recovered", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(recovered)
        recovered!!.close()
        MarklineEngine.release()
    }

    @Test
    fun publicBuildApisFailClearlyWhenEngineIsNotInitialized() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        MarklineEngine.release()
        val param = MarklineParam("text", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))

        try {
            expectNotInitialized { MarklineEngine.canParse("text") }
            expectNotInitialized { MarklineEngine.buildDocument(param) }
            expectNotInitialized { MarklineDocumentBuilder(param) }
            expectNotInitialized { MarklineStream(param) }
        } finally {
            MarklineInitializer.init(application)
        }
    }

    private fun expectNotInitialized(block: () -> Unit) {
        try {
            block()
            throw AssertionError("Expected an initialization error")
        } catch (error: IllegalStateException) {
            assertTrue(error.message?.contains("MarklineInitializer.init") == true)
        }
    }
}
