//
//  MarklineEngineLifecycleStressTest.kt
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
        MarklineEngine.init(application)
        val document = MarklineEngine.buildDocument(MarklineParam("# still alive", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        val widthBefore = document!!.getWidth()

        MarklineEngine.init(application)
        MarklineEngine.init(application)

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
        MarklineEngine.init(application)
        MarklineEngine.init(application)
        val liveBefore = MarklineEngine.nativeHandleTelemetry().document.live
        repeat(16) { assertTrue(MarklineEngine.canParse("**parse** $it")) }
        assertEquals(liveBefore, MarklineEngine.nativeHandleTelemetry().document.live)
        MarklineEngine.release()
    }

    @Test
    fun canParseUsesParserWithoutAllocatingNativeRenderHandles() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineEngine.init(application)
        MarklineEngine.init(application)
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
        MarklineEngine.init(application)
        MarklineEngine.init(application)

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
        MarklineEngine.init(application)
        repeat(32) { generation ->
            MarklineEngine.init(application)
            val document = DocumentBuildSession(MarklineParam(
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
        MarklineEngine.init(application)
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
        MarklineEngine.init(application)
        MarklineEngine.release()
        val param = MarklineParam("text", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))

        try {
            expectNotInitialized { MarklineEngine.canParse("text") }
            expectNotInitialized { MarklineEngine.buildDocument(param) }
            expectNotInitialized { DocumentBuildSession(param) }
            expectNotInitialized { MarklineStream(param) }
        } finally {
            MarklineEngine.init(application)
        }
    }

    private fun expectNotInitialized(block: () -> Unit) {
        try {
            block()
            throw AssertionError("Expected an initialization error")
        } catch (error: IllegalStateException) {
            assertTrue(error.message?.contains("MarklineEngine.init") == true)
        }
    }
}
