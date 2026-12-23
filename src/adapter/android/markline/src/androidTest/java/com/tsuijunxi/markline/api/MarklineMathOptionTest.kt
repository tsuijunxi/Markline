//
//  MarklineMathOptionTest.kt
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

@RunWith(AndroidJUnit4::class)
class MarklineMathOptionTest {
    private fun param(enabled: Boolean = false): MarklineParam {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        MarklineEngine.init(context.applicationContext as Application)
        return MarklineParam("\\[literal\\] and \\(x_1\\)", MLSize(360f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), enableMath = enabled)
    }

    @Test fun defaultPreservesEscapesAndOptInSurvivesCopies() {
        val ordinary = param()
        assertFalse(ordinary.enableMath)
        MarklineEngine.buildDocument(ordinary)!!.use { assertEquals("[literal] and (x_1)", it.getRawContent()) }
        val enabled = param(true).withMaxWidth(MLSize(320f, TypedValue.COMPLEX_UNIT_DIP))
            .withLayoutStyle(MarklineStyle()).withContent(ordinary.content)
        assertTrue(enabled.enableMath)
        MarklineEngine.buildDocument(enabled)!!.use { assertEquals("literal and x_1", it.getRawContent()) }
    }

    @Test fun streamPreservesExplicitMathChoice() {
        for (enabled in listOf(false, true)) {
            val stream = MarklineStream(param(enabled))
            val done = CountDownLatch(1)
            var text: String? = null
            try {
                stream.appendChunk("before \\(x_1\\) after") { it.document?.close() }
                stream.finish { update ->
                    text = update.document?.getRawContent()
                    update.document?.close()
                    done.countDown()
                }
                assertTrue(done.await(10, TimeUnit.SECONDS))
                assertEquals(if (enabled) "before x_1 after" else "before (x_1) after", text)
            } finally { stream.close() }
        }
    }
}
