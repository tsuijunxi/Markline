//
//  MarklineDefaultFontFamilyRegressionTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.app.Application
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.native_.graphic.FontStyle
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import kotlin.math.abs

@RunWith(AndroidJUnit4::class)
class MarklineDefaultFontFamilyRegressionTest {
    private val probe = "iiii WWWW The afternoon proof"

    private fun width(family: String?, style: FontStyle = FontStyle.Regular): Float {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        MarklineEngine.init(instrumentation.targetContext.applicationContext as Application)
        val size = MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)
        val maxWidth = MLSize(360f, TypedValue.COMPLEX_UNIT_DIP)
        val param = if (family == null) MarklineParam(probe, maxWidth, size, fontStyle = style.value)
            else MarklineParam(probe, maxWidth, size, fontName = family, fontStyle = style.value)
        return requireNotNull(MarklineEngine.buildDocument(param)).use {
            val fragments = it.findText(probe).single().fragments
            assertEquals(1, fragments.size)
            fragments.single().width
        }
    }

    @Test fun defaultAndGenericSansUseProportionalDefaultFamily() {
        val expected = width("Roboto")
        assertEquals(expected, width(null), 0.02f)
        listOf("sans", "sans-serif", "System", " SaNs-SeRiF ").forEach {
            assertEquals(it, expected, width(it), 0.02f)
        }
        assertTrue("An explicit code font must remain distinct", abs(expected - width("monospace")) > 1f)
    }

    @Test fun missingDefaultStylesUseRealProportionalStyleFallbacks() {
        for ((suffix, style) in listOf("Bold" to FontStyle.Bold, "Italic" to FontStyle.Italic,
            "BoldItalic" to FontStyle.BoldItalic)) {
            val family = if (File("/system/fonts/Roboto-$suffix.ttf").isFile) "Roboto" else "Source Sans Pro"
            assertEquals(suffix, width(family, style), width(null, style), 0.02f)
        }
    }
}
