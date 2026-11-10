//
//  AndroidBuilderHandleRegistryTest.kt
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
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class AndroidBuilderHandleRegistryTest {
    @Test
    fun successfulAndRepeatedCloseLeaveNoBuilderHandles() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val before = MarklineDocumentBuilder.activeNativeBuilderHandlesForTesting()
        val documentsBefore = MarklineDocumentBuilder.activeNativeDocumentHandlesForTesting()
        val builder = MarklineDocumentBuilder(MarklineParam(
            "# handle registry", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        val document = builder.build()
        builder.close()
        assertEquals(before, MarklineDocumentBuilder.activeNativeBuilderHandlesForTesting())
        document?.close()
        document?.close()
        assertEquals(documentsBefore, MarklineDocumentBuilder.activeNativeDocumentHandlesForTesting())
    }
}
