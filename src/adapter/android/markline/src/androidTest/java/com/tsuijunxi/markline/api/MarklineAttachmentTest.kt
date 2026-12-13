//
//  MarklineAttachmentTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.util.TypedValue
import android.view.View
import android.widget.TextView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.R
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.atomic.AtomicInteger

@RunWith(AndroidJUnit4::class)
class MarklineAttachmentTest {
    private fun accessibleText(document: MarklineDocument): String = document.getAccessibilityNodes()
        .filter { it.role == MarklineAccessibilityRole.TEXT || it.role == MarklineAccessibilityRole.PARAGRAPH || it.role == MarklineAccessibilityRole.HEADING }.joinToString("") { it.label.orEmpty() }

    @Test
    fun imageParagraphPublishesAndMountsNativeView() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val document = MarklineEngine.buildDocument(MarklineParam(
            "Before ![sample](https://example.com/sample.png) after",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return
        assertTrue(document.hasCustomViews())
        assertEquals(1, document.attachmentViews.size)
        val image = document.attachmentViews.single()
        assertEquals(320.0, image.getViewWidth(), 0.01)
        assertEquals(180.0, image.getViewHeight(), 0.01)
        assertTrue(document.getAccessibilityNodes().any { it.role == MarklineAccessibilityRole.IMAGE && it.label == "sample" })

        instrumentation.runOnMainSync {
            val view = MarklineView(application)
            view.mountDocument(document)
            val width = (320f * application.resources.displayMetrics.density).toInt()
            view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED))
            view.layout(0, 0, view.measuredWidth, view.measuredHeight)
            val bitmap = Bitmap.createBitmap(view.width, view.height, Bitmap.Config.ARGB_8888)
            view.draw(Canvas(bitmap))
            assertTrue("image view was not mounted", view.childCount >= 2)
            assertEquals(View.VISIBLE, view.findViewById<TextView>(R.id.markline_image_retry_tv).visibility)
            bitmap.recycle()
        }
        document.close()
    }

    @Test
    fun unsafeImageFallsBackToAltTextWithoutNativeViewOrInteraction() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val document = MarklineEngine.buildDocument(MarklineParam(
            "Before ![blocked image](javascript:alert) after",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return

        assertFalse(document.hasCustomViews())
        assertTrue(document.attachmentViews.isEmpty())
        assertFalse(document.getAccessibilityNodes().any { it.role == MarklineAccessibilityRole.IMAGE || it.url == "javascript:alert" })
        assertTrue(accessibleText(document).contains("blocked image"))
        document.close()
    }

    @Test
    fun rawHtmlImageUsesPlatformViewAndUnsafeSourceFallsBackToAltText() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val document = MarklineEngine.buildDocument(MarklineParam(
            "<img src=\"https://example.com/raw.png\" alt=\"raw image\" width=\"40\" height=\"20\"> and <img src=\"javascript:bad\" alt=\"blocked raw image\">",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return

        assertTrue(document.hasCustomViews())
        assertEquals(1, document.attachmentViews.size)
        assertTrue(document.getAccessibilityNodes().any {
            it.role == MarklineAccessibilityRole.IMAGE && it.url == "https://example.com/raw.png" && it.label == "raw image"
        })
        assertFalse(document.getAccessibilityNodes().any { it.url == "javascript:bad" })
        assertTrue(accessibleText(document).contains("blocked raw image"))
        document.close()
    }

    @Test
    fun rawHtmlLinkKeepsInteractionAndBlocksUnsafeScheme() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val document = MarklineEngine.buildDocument(MarklineParam(
            "<a href=\"https://example.com/raw\">raw link</a> and <a href=\"javascript:bad\">blocked link</a>",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return

        val links = document.getAccessibilityNodes().filter { it.role == MarklineAccessibilityRole.LINK }
        assertEquals(1, links.size)
        assertEquals("https://example.com/raw", links.single().url)
        assertFalse(document.getAccessibilityNodes().any { it.url == "javascript:bad" })
        document.close()
    }

    @Test
    fun registeredCustomHtmlTagReachesCallbacks() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val layouts = AtomicInteger()
        val renders = AtomicInteger()
        val custom = CustomViewParam({ attributes ->
            assertEquals("sample", attributes["id"])
            layouts.incrementAndGet()
            CustomViewSize(24.0, 12.0)
        }, { context, attributes, width, height, depth ->
            assertEquals("sample", attributes["id"])
            assertEquals(24.0, width, 0.0)
            assertEquals(12.0, height, 0.0)
            assertEquals(0.0, depth, 0.0)
            assertEquals(width, attributes["width"]?.toDoubleOrNull() ?: Double.NaN, 0.0)
            assertEquals(height, attributes["height"]?.toDoubleOrNull() ?: Double.NaN, 0.0)
            assertEquals(depth, attributes["depth"]?.toDoubleOrNull() ?: Double.NaN, 0.0)
            renders.incrementAndGet()
            View(context)
        })
        requireNotNull(MarklineEngine.buildDocument(MarklineParam(
            "before <MARKLINE-WIDGET id=\"sample\" /> after",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP),
            customViews = mapOf("MARKLINE-WIDGET" to custom)))).use { document ->
            assertEquals(1, layouts.get())
            assertEquals(0, renders.get())
            assertTrue(document.hasCustomViews())
            instrumentation.runOnMainSync { document.attachmentViews.single().getAndroidView(application) }
            assertEquals(1, renders.get())
        }
    }

    @Test
    fun customCallbacksCannotOverrideBuiltinScriptTags() {
        val application = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(application)
        val layoutCalls = AtomicInteger()
        val custom = CustomViewParam({ layoutCalls.incrementAndGet(); CustomViewSize(24.0, 12.0) },
            { context, _, _, _, _ -> View(context) })
        requireNotNull(MarklineEngine.buildDocument(MarklineParam(
            "value<sup>2</sup> and H<sub>2</sub>O", MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), customViews = mapOf("sup" to custom, "sub" to custom)))).use { document ->
            assertEquals(0, layoutCalls.get())
            assertFalse(document.hasCustomViews())
        }
    }

    @Test
    fun tableAttachmentPublishesItsViewOrFallsBackToText() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(application)
        for (available in listOf(true, false)) {
            val creations = AtomicInteger()
            val custom = CustomViewParam({ CustomViewSize(24.0, 12.0) },
                { context, _, _, _, _ -> creations.incrementAndGet(); View(context) })
            val document = requireNotNull(MarklineEngine.buildDocument(MarklineParam(
                "| Content |\n| --- |\n| before <markline-widget>fallback</markline-widget> after |",
                MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP),
                customViews = if (available) mapOf("markline-widget" to custom) else emptyMap())))
            try {
                assertEquals(available, document.hasCustomViews())
                if (!available) assertTrue(document.getRawContent().orEmpty().contains("fallback"))
                instrumentation.runOnMainSync {
                    val width = kotlin.math.ceil(320.0 * application.resources.displayMetrics.density).toInt()
                    val bitmap = Bitmap.createBitmap(width, 512, Bitmap.Config.ARGB_8888)
                    val canvas = Canvas(bitmap)
                    val graphics = Graphics2D(application, canvas)
                    val root = android.widget.FrameLayout(application)
                    graphics.setRootView(root)
                    try {
                        assertTrue(document.paintFullPlan(graphics, 0, 0))
                        assertEquals(available, creations.get() > 0)
                    } finally { graphics.releaseCommittedTextBitmap(); bitmap.recycle() }
                }
            } finally { document.close() }
        }
    }

}
