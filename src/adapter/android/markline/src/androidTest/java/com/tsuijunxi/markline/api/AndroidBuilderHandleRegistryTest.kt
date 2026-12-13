//
//  AndroidBuilderHandleRegistryTest.kt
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
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class AndroidBuilderHandleRegistryTest {
    @Test
    fun successfulAndRepeatedCloseLeaveNoBuilderHandles() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val before = DocumentBuildSession.activeNativeBuilderHandlesForTesting()
        val documentsBefore = DocumentBuildSession.activeNativeDocumentHandlesForTesting()
        val builder = DocumentBuildSession(MarklineParam(
            "# handle registry", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        val document = builder.build()
        builder.close()
        assertEquals(before, DocumentBuildSession.activeNativeBuilderHandlesForTesting())
        document?.close()
        document?.close()
        assertEquals(documentsBefore, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
    }
}
