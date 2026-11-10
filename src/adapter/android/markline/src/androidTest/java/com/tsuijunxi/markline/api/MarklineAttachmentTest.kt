//
//  MarklineAttachmentTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.util.TypedValue
import android.view.View
import android.widget.TextView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.plugin.ICustomViewGenerator
import com.tsuijunxi.markline.native_.utils.IView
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
        MarklineInitializer.init(application)
        val document = MarklineEngine.buildDocument(MarklineParam(
            "Before ![sample](https://example.com/sample.png) after",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return
        assertTrue(document.hasCustomViews())
        assertEquals(1, document.getCustomViewList().size)
        val image = document.getCustomViewList().single()
        assertEquals(320.0, image.getViewWidth(), 0.01)
        assertEquals(180.0, image.getViewHeight(), 0.01)
        assertTrue(document.getAccessibilityNodes().any { it.role == MarklineAccessibilityRole.IMAGE && it.label == "sample" })

        instrumentation.runOnMainSync {
            val view = MarklineView(application)
            view.bindMarklineDocument(document)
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
        MarklineInitializer.init(application)
        val document = MarklineEngine.buildDocument(MarklineParam(
            "Before ![blocked image](javascript:alert) after",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return

        assertFalse(document.hasCustomViews())
        assertTrue(document.getCustomViewList().isEmpty())
        assertFalse(document.getAccessibilityNodes().any { it.role == MarklineAccessibilityRole.IMAGE || it.url == "javascript:alert" })
        assertTrue(accessibleText(document).contains("blocked image"))
        document.close()
    }

    @Test
    fun rawHtmlImageUsesPlatformViewAndUnsafeSourceFallsBackToAltText() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val document = MarklineEngine.buildDocument(MarklineParam(
            "<img src=\"https://example.com/raw.png\" alt=\"raw image\" width=\"40\" height=\"20\"> and <img src=\"javascript:bad\" alt=\"blocked raw image\">",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return

        assertTrue(document.hasCustomViews())
        assertEquals(1, document.getCustomViewList().size)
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
        MarklineInitializer.init(application)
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
    fun registeredCustomHtmlTagReachesGenerator() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val layoutCalls = AtomicInteger()
        val builder = MarklineDocumentBuilder(MarklineParam(
            "before <MARKLINE-WIDGET id=\"sample\" /> after",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        builder.registerViewGenerator("MARKLINE-WIDGET", object : ICustomViewGenerator {
            override fun createView(name: String, attribute: Map<String, String>): IView {
                assertEquals("markline-widget", name)
                assertEquals("sample", attribute["id"])
                assertEquals(24.0, attribute["width"]?.toDoubleOrNull() ?: Double.NaN, 0.0)
                assertEquals(12.0, attribute["height"]?.toDoubleOrNull() ?: Double.NaN, 0.0)
                assertEquals(0.0, attribute["depth"]?.toDoubleOrNull() ?: Double.NaN, 0.0)
                return TestCustomView()
            }

            override fun layoutView(name: String, attribute: Map<String, String>): FloatArray {
                layoutCalls.incrementAndGet()
                return floatArrayOf(24f, 12f, 0f)
            }
        })

        val document = builder.build()
        assertNotNull(document)
        assertEquals(1, layoutCalls.get())
        assertTrue(document?.hasCustomViews() == true)
        document?.close()
    }

    @Test
    fun customGeneratorCannotOverrideBuiltinScriptTags() {
        val application = InstrumentationRegistry.getInstrumentation()
            .targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        val layoutCalls = AtomicInteger()
        val builder = MarklineDocumentBuilder(MarklineParam(
            "value<sup>2</sup> and H<sub>2</sub>O",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
            MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        val generator = object : ICustomViewGenerator {
            override fun createView(name: String, attribute: Map<String, String>): IView? = null
            override fun layoutView(name: String, attribute: Map<String, String>): FloatArray {
                layoutCalls.incrementAndGet()
                return floatArrayOf(24f, 12f, 0f)
            }
        }
        builder.registerViewGenerator("sup", generator)
        builder.registerViewGenerator("sub", generator)

        val document = builder.build()
        assertNotNull(document)
        assertEquals(0, layoutCalls.get())
        assertFalse(document?.hasCustomViews() == true)
        document?.close()
    }

    @Test
    fun tableAttachmentPublishesItsViewOrFallsBackToText() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineInitializer.init(application)
        for (available in listOf(true, false)) {
            val positions = AtomicInteger()
            val builder = MarklineDocumentBuilder(MarklineParam(
                "| Content |\n| --- |\n| before <markline-widget>fallback</markline-widget> after |",
                MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
            builder.registerViewGenerator("markline-widget", object : ICustomViewGenerator {
                override fun layoutView(name: String, attribute: Map<String, String>) = floatArrayOf(24f, 12f, 0f)
                override fun createView(name: String, attribute: Map<String, String>): IView? {
                    return if (available) TestCustomView { positions.incrementAndGet() } else null
                }
            })
            val document = builder.build()
            assertNotNull(document)
            document ?: continue
            try {
                instrumentation.runOnMainSync {
                    val width = kotlin.math.ceil(320.0 * application.resources.displayMetrics.density).toInt()
                    val bitmap = Bitmap.createBitmap(width, 512, Bitmap.Config.ARGB_8888)
                    val canvas = Canvas(bitmap)
                    try {
                        assertTrue(document.paintDocument(Graphics2D(application, canvas), 0, 0))
                        assertEquals(available, positions.get() > 0)
                    } finally {
                        bitmap.recycle()
                    }
                }
            } finally {
                document.close()
            }
        }
    }
}

private class TestCustomView(private val onPositioned: (() -> Unit)? = null) : IView {
    override fun setX(x: Double) { onPositioned?.invoke() }
    override fun setY(y: Double) = Unit
    override fun getViewWidth(): Double = 24.0
    override fun getViewHeight(): Double = 12.0
    override fun getViewDepth(): Double = 0.0
    override fun getAndroidView(context: Context): View = View(context)
    override fun paintAndroidView(graphics2D: Graphics2D) = Unit
}
