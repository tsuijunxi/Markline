package com.tsuijunxi.markline.api

import android.app.Application
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.util.TypedValue
import android.view.View
import android.widget.ScrollView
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

    @Test fun cachedLatexRetriesTransientResultsAndChecksInputs() {
        var calls = 0
        val provider = CustomElementRegistration.cachedLatex { _, _ ->
            if (++calls == 1) return@cachedLatex null
            val status = if (calls == 2) CustomElementStatus.Pending else CustomElementStatus.Ready
            PreparedCustomElement.hosted(CustomElementSize(20.0, 14.0), status = status) { _, _, _ ->
                error("Preparing formulas must not create Views")
            }
        }.provider
        fun prepare(body: String = "x", display: Boolean = false, width: Double = 240.0,
            start: Int = 0, color: Int = 1): PreparedCustomElement? {
            val request = CustomElementRequest(CustomElementKind.LaTeX.ordinal, "", CustomElementStructure.Inline.ordinal,
                emptyMap(), body, "id", start, start + 3, display)
            val layout = CustomElementContext(doubleArrayOf(0.0, width, 0.0, 500.0, 17.0, 2.0), "body", 0, color, 0, 0L)
            return provider.prepare(request, layout)
        }
        assertNull(prepare())
        assertEquals(CustomElementStatus.Pending, prepare()?.status)
        val first = requireNotNull(prepare())
        assertSame(first, prepare())
        assertEquals(3, calls)
        assertNotSame(first, prepare(body = "y"))
        assertNotSame(first, prepare(display = true))
        assertNotSame(first, prepare(width = 200.0))
        assertNotSame(first, prepare(start = 3))
        assertNotSame(first, prepare(color = 2))
    }

    @Test fun cachedLatexMountsOnlyNearbyRowsAndRestoresRepeatedFormulasOnReturn() {
        val app = application()
        val source = (1..48).joinToString("\n\n") { "Item $it $" + "x$" }
        val registration = CustomElementRegistration.cachedLatex { request, _ ->
            val offset = request.sourceStart
            PreparedCustomElement.hosted(CustomElementSize(24.0, 16.0)) { context, _, _ ->
                View(context).apply { tag = offset }
            }
        }
        val intent = Intent().setClassName(instrumentation.context.packageName,
            MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val activity = instrumentation.startActivitySync(intent)
        lateinit var body: MarklineView
        lateinit var scroll: ScrollView
        val density = app.resources.displayMetrics.density
        fun viewport(bottom: Boolean): Set<Int> {
            instrumentation.runOnMainSync {
                scroll.scrollTo(0, if (bottom) body.height - scroll.height else 0)
            }
            instrumentation.waitForIdleSync()
            val offsets = mutableSetOf<Int>()
            instrumentation.runOnMainSync {
                for (i in 0 until body.childCount) {
                    val child = body.getChildAt(i)
                    val offset = child.tag as? Int ?: continue
                    assertTrue(child.width > 0 && child.height > 0)
                    assertTrue(offsets.add(offset))
                }
                assertTrue(offsets.size in 1 until 48)
            }
            return offsets
        }
        try {
            val document = requireNotNull(MarklineEngine.buildDocument(param(source, registration, true)))
            document.use {
                instrumentation.runOnMainSync {
                    body = MarklineView(activity)
                    body.mountDocument(document)
                    scroll = ScrollView(activity)
                    scroll.addView(body, (240 * density).toInt(), -2)
                    activity.setContentView(scroll, android.view.ViewGroup.LayoutParams((240 * density).toInt(), (160 * density).toInt()))
                }
                try {
                    instrumentation.waitForIdleSync()
                    val first = viewport(false)
                    val last = viewport(true)
                    assertTrue(first.intersect(last).isEmpty())
                    assertEquals(first, viewport(false))
                } finally {
                    instrumentation.runOnMainSync { body.release() }
                }
            }
        } finally {
            instrumentation.runOnMainSync { activity.finish() }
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
