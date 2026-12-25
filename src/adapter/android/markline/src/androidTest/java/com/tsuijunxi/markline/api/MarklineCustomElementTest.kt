package com.tsuijunxi.markline.api

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.util.TypedValue
import android.view.View
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.plugin.CustomImageView
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.atomic.AtomicInteger

@RunWith(AndroidJUnit4::class)
class MarklineCustomElementTest {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private fun application(): Application = (instrumentation.targetContext.applicationContext as Application).also { MarklineEngine.init(it) }
    private fun param(source: String, registration: CustomElementRegistration, math: Boolean = false) = MarklineParam(
        source, MLSize(240f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP),
        foregroundColor = Color.BLUE, backgroundColor = Color.YELLOW, customElements = listOf(registration), enableMath = math)

    @Test fun businessImageCanReturnFrozenPixelsWithoutMountingAView() {
        val context = application()
        val source = Bitmap.createBitmap(8, 8, Bitmap.Config.ARGB_8888).apply { eraseColor(Color.GREEN) }
        val provider = CustomElementProvider { request, layout ->
            assertEquals(CustomElementKind.Image, request.kind)
            assertEquals(Color.BLUE, layout.foregroundColor)
            assertEquals(Color.YELLOW, layout.backgroundColor)
            assertTrue(layout.rasterScale >= 1)
            PreparedCustomElement.drawable(source, CustomElementSize(32.0, 18.0, 2.0), accessibilityText = "Photo")
        }
        try {
            requireNotNull(MarklineEngine.buildDocument(param("![Photo](https://example.test/image.png)",
                CustomElementRegistration(CustomElementKey.Image, provider)))).use { document ->
                assertFalse(document.hasCustomViews())
                source.eraseColor(Color.RED) // Already published pixels must stay green.
                instrumentation.runOnMainSync {
                    val view = MarklineView(context)
                    try {
                        view.mountDocument(document)
                        val width = (240 * context.resources.displayMetrics.density).toInt()
                        view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED))
                        view.layout(0, 0, width, view.measuredHeight)
                        val output = Bitmap.createBitmap(width, view.height, Bitmap.Config.ARGB_8888)
                        try {
                            view.draw(Canvas(output))
                            val pixels = IntArray(width * view.height); output.getPixels(pixels, 0, width, 0, 0, width, view.height)
                            assertTrue("Prepared bitmap must be painted on the document canvas", pixels.any { it == Color.GREEN })
                            assertFalse(pixels.any { it == Color.RED })
                        } finally { output.recycle() }
                    } finally { view.release() }
                }
            }
        } finally { source.recycle() }
    }

    @Test fun explicitImageDeclineUsesBuiltinWithoutPreparingBusinessContent() {
        application()
        val calls = AtomicInteger()
        val provider = CustomElementProvider(declaration = { CustomElementDeclaration.NotHandled }) { _, _ -> calls.incrementAndGet(); null }
        requireNotNull(MarklineEngine.buildDocument(param("![Photo](https://example.test/image.png)",
            CustomElementRegistration(CustomElementKey.Image, provider)))).use { document ->
            assertEquals(0, calls.get())
            assertTrue(document.attachmentViews.single() is CustomImageView)
        }
    }

    @Test fun latexProviderReceivesBodyAndItsBaselineSurvivesPublication() {
        application()
        val calls = AtomicInteger()
        val provider = CustomElementProvider { request, _ ->
            assertEquals(CustomElementKind.LaTeX, request.kind); assertEquals("x+1", request.body)
            assertFalse(request.displayMath); calls.incrementAndGet()
            PreparedCustomElement.hosted(CustomElementSize(30.0, 12.0, 3.0), accessibilityText = "formula") { context, _, _ -> View(context) }
        }
        requireNotNull(MarklineEngine.buildDocument(param("Before $" + "x+1$ after", CustomElementRegistration(CustomElementKey.LaTeX, provider), true))).use { document ->
            assertEquals(1, calls.get())
            val view = document.attachmentViews.single()
            assertEquals(12.0, view.getViewHeight(), 0.01); assertEquals(3.0, view.getViewDepth(), 0.01)
        }
    }

    @Test fun failedContainerPreparationKeepsTheDeclaredMarkdownBody() {
        application()
        val provider = CustomElementProvider(declaration = {
            CustomElementDeclaration(markdownIdentifier = "body", markdownSource = "## Heading\n\nReadable **body**.")
        }) { _, _ -> null }
        requireNotNull(MarklineEngine.buildDocument(param("<card>opaque payload</card>",
            CustomElementRegistration(CustomElementKey.tag("card"), provider, CustomElementStructure.MarkdownContainer)))).use { document ->
            assertFalse(document.hasCustomViews())
            assertEquals(1, document.findText("Readable body.").size)
            assertTrue(document.findText("opaque payload").isEmpty())
        }
    }
}
