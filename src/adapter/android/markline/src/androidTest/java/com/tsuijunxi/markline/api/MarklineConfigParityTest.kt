//
//  MarklineConfigParityTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.graphics.Color
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.graphic.AndroidFontCatalogHost
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklineConfigParityTest {
    @Test fun kotlinSyntaxDefaultsMatchTheNativeColorFieldList() {
        MarklineEngine.init(InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application)
        val actual = MarklineConfig.snapshot()
        val defaults = MarklineStyle()
        assertEquals(defaults.codePlainColor, actual.codePlainColor)
        assertEquals(defaults.codeKeywordColor, actual.codeKeywordColor)
        assertEquals(defaults.codeStringColor, actual.codeStringColor)
        assertEquals(defaults.codeCommentColor, actual.codeCommentColor)
        assertEquals(defaults.codeNumberColor, actual.codeNumberColor)
        assertEquals(defaults.codeOperatorColor, actual.codeOperatorColor)
        assertEquals(defaults.codeTypeColor, actual.codeTypeColor)
        assertEquals(defaults.codeFunctionColor, actual.codeFunctionColor)
        assertEquals(defaults.codePropertyColor, actual.codePropertyColor)
        assertEquals(defaults.codePreprocessorColor, actual.codePreprocessorColor)
    }

    @Test
    fun publicFontRegistrationExtendsTheActiveCatalog() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val previousGeneration = AndroidFontCatalogHost.generation()

        assertTrue(MarklineEngine.registerFontFaces(listOf(MarklineFontFace("PublicFixture", "test.ttf", defaultSans = true))))
        assertTrue(AndroidFontCatalogHost.generation() > previousGeneration)
        assertTrue(AndroidFontCatalogHost.shapeFirstGlyph("test.ttf", "A") > 0)
    }

    @Test
    fun resolvedImageIntrinsicSizeReplacesThePlaceholderAspectRatio() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val resource = "https://example.com/android-intrinsic-${System.nanoTime()}.png"
        val param = MarklineParam("![wide]($resource)", MLSize(160f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
        val placeholder = MarklineEngine.buildDocument(param)
        assertNotNull(placeholder)
        placeholder ?: return
        assertTrue(placeholder.usesResource(resource))
        val placeholderHeight = placeholder.getHeight()

        MarklineEngine.publishImageIntrinsicSize(resource, 400, 200)
        val resolved = MarklineEngine.buildDocument(param)
        assertNotNull(resolved)
        resolved ?: return
        assertTrue(resolved.getHeight() < placeholderHeight)
        placeholder.close()
        resolved.close()
    }

    @Test
    fun invalidGlobalLayoutMetricsDoNotPoisonDocumentBuilds() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineEngine.init(application)

        try {
            MarklineConfig.setTableBorderWidth(Float.NaN)
            MarklineConfig.setQuoteLeftRuleWidth(-10f)
            MarklineConfig.setListLeftPadding(Float.POSITIVE_INFINITY)
            MarklineConfig.setTableCellInsets(-1, -2, 4, Int.MAX_VALUE)
            val document = MarklineEngine.buildDocument(MarklineParam(
                "| A | B |\n| - | - |\n| one | two |",
                MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
                MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
            assertNotNull(document)
            document?.close()
        } finally {
            MarklineConfig.setTableBorderWidth(1f)
            MarklineConfig.setQuoteLeftRuleWidth(4f)
            MarklineConfig.setListLeftPadding(0f)
            MarklineConfig.setTableCellInsets(5, 8, 5, 8)
        }
    }

    @Test
    fun publicParameterDefaultsUseNaturalAlignmentAndSharedLineHeight() {
        val param = MarklineParam("text", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
        assertEquals(TexAlignment.NATURAL, param.alignment)
        assertEquals(0.35, param.lineHeightMultiple, 0.0001)
    }

    @Test
    fun androidExposesSharedCodeListAndStrikeThroughConfiguration() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineEngine.init(application)

        try {
            MarklineConfig.setShowsCodeBlockLineNumbers(false)
            MarklineConfig.setListLeftPadding(12f)
            MarklineConfig.setStrikeThroughBorderWidth(2f)
            MarklineConfig.setStrikeThroughColor(Color.RED)

            val content = """
                - list item with ~~deleted text~~

                ```text
                a deliberately wide code line that publishes an block container
                ```
            """.trimIndent()
            val document = MarklineEngine.buildDocument(MarklineParam(content, MLSize(150f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
            assertNotNull(document)
            document ?: return
            assertTrue(document.getBlockContainers().any { it.kind == MarklineBlockContainerKind.CODE_BLOCK })
            document.close()
        } finally {
            MarklineConfig.setShowsCodeBlockLineNumbers(true)
            MarklineConfig.setListLeftPadding(0f)
            MarklineConfig.setStrikeThroughBorderWidth(1f)
            MarklineConfig.setStrikeThroughColor(Color.BLACK)
        }
    }
}
