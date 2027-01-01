//
//  MarklineAppearanceTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.runtime.DocumentBuildSession
import com.tsuijunxi.markline.native_.runtime.MarklineLatestOnlyExecutor

import android.app.Application
import android.graphics.Color
import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.Looper
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

@RunWith(AndroidJUnit4::class)
class MarklineAppearanceTest {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private fun main(block: () -> Unit) = instrumentation.runOnMainSync(block)
    private fun application(): Application = (instrumentation.targetContext.applicationContext as Application).also { MarklineEngine.init(it) }
    private fun param(size: Float = 16f, content: String = "A paragraph with enough text to wrap when the font grows.") = MarklineParam(
        content, MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(size, TypedValue.COMPLEX_UNIT_DIP),
        foregroundColor = Color.RED, backgroundColor = Color.WHITE, layoutStyle = MarklineStyle(linkForegroundColor = Color.RED))
    private fun bound(view: MarklineView): MarklineDocument = MarklineView::class.java.getDeclaredField("document").let {
        it.isAccessible = true
        it.get(view) as MarklineDocument
    }
    private fun executor(view: MarklineView): MarklineLatestOnlyExecutor = MarklineView::class.java.getDeclaredField("relayoutExecutor").let {
        it.isAccessible = true
        it.get(view) as MarklineLatestOnlyExecutor
    }
    private fun await(latch: CountDownLatch) { assertTrue("appearance callback timed out", latch.await(20, TimeUnit.SECONDS)) }

    @Test fun explicitCodePaletteAndNativeHeaderFollowAppearanceInBothDirections() {
        val context = application()
        val source = "| Name | Value |\n| --- | --- |\n| Body | Text |\n\n```cpp\nint value = 42; // comment\n```"
        fun themed(dark: Boolean): MarklineParam {
            val code = if (dark) Color.CYAN else Color.MAGENTA
            return MarklineParam(source, MLSize(240f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP),
                foregroundColor = if (dark) Color.WHITE else Color.BLACK,
                backgroundColor = if (dark) Color.BLACK else Color.WHITE,
                layoutStyle = MarklineStyle(tableBackgroundColor = if (dark) 0xff1c1e23.toInt() else 0xfffafafa.toInt(),
                    tableHeaderBackgroundColor = if (dark) 0xff323946.toInt() else 0xffe5e7eb.toInt(),
                    codeBackgroundColor = if (dark) 0xff202020.toInt() else 0xffeeeeee.toInt(),
                    showsCodeBlockLanguage = true, showsCodeBlockCopyButton = true,
                    codePlainColor = code, codeKeywordColor = code, codeStringColor = code, codeCommentColor = code,
                    codeNumberColor = code, codeOperatorColor = code, codeTypeColor = code, codeFunctionColor = code,
                    codePropertyColor = code, codePreprocessorColor = code, codeLineNumberColor = Color.GREEN))
        }
        lateinit var host: MarklineView
        requireNotNull(MarklineEngine.buildDocument(themed(false))).use { original ->
            main { host = MarklineView(context); host.mountDocument(original) }
            try {
                for (dark in listOf(true, false)) {
                    val done = CountDownLatch(1)
                    main { host.updateAppearance(themed(dark)) { assertTrue(it); done.countDown() } }
                    await(done)
                    main {
                        val doc = bound(host)
                        assertEquals(source, doc.param.content)
                        assertEquals(themed(dark).foregroundColor, doc.param.foregroundColor)
                        val width = (240 * screenDensity).toInt()
                        host.measure(android.view.View.MeasureSpec.makeMeasureSpec(width, android.view.View.MeasureSpec.EXACTLY),
                            android.view.View.MeasureSpec.makeMeasureSpec(0, android.view.View.MeasureSpec.UNSPECIFIED))
                        host.layout(0, 0, width, host.measuredHeight)
                        val bitmap = Bitmap.createBitmap(width, host.height, Bitmap.Config.ARGB_8888)
                        try {
                            host.draw(Canvas(bitmap))
                            val pixels = IntArray(bitmap.width * bitmap.height)
                            bitmap.getPixels(pixels, 0, bitmap.width, 0, 0, bitmap.width, bitmap.height)
                            assertTrue("explicit code palette must reach drawn glyphs", pixels.any { it == if (dark) Color.CYAN else Color.MAGENTA })
                            assertTrue("line number palette must reach drawn glyphs", pixels.any { it == Color.GREEN })
                            assertTrue("table body must use the host fill", pixels.count { it == if (dark) 0xff1c1e23.toInt() else 0xfffafafa.toInt() } > 500)
                            assertTrue("table header must use the host fill", pixels.count { it == if (dark) 0xff323946.toInt() else 0xffe5e7eb.toInt() } > 500)
                        } finally { bitmap.recycle() }
                        fun checkHeaders(view: android.view.View) {
                            if (view is android.widget.TextView && (view.text.toString() == "cpp" || view is android.widget.Button))
                                assertEquals(doc.param.foregroundColor, view.currentTextColor)
                            if (view is android.view.ViewGroup) for (i in 0 until view.childCount) checkHeaders(view.getChildAt(i))
                        }
                        checkHeaders(host)
                    }
                }
            } finally { main { host.release() } }
        }
    }

    @Test fun appearanceCanReplaceCustomAttachmentFactories() {
        val context = application()
        fun callbacks(color: Int) = testHostedElement({ CustomElementSize(40.0, 20.0) }, { ctx, _, _, _, _ ->
            android.widget.TextView(ctx).apply { text = "badge"; setTextColor(color); tag = "theme-badge" }
        })
        val initial = param(content = "<badge>Ready</badge>").withCustomElements(elements(mapOf("badge" to callbacks(Color.BLACK))))
        requireNotNull(MarklineEngine.buildDocument(initial)).use { original ->
            lateinit var host: MarklineView
            val done = CountDownLatch(1)
            main {
                host = MarklineView(context); host.mountDocument(original)
                host.updateAppearance(param().withCustomElements(elements(mapOf("badge" to callbacks(Color.WHITE))))) { assertTrue(it); done.countDown() }
            }
            try {
                await(done)
                main {
                    val native = bound(host).attachmentViews.single().getAndroidView(context) as android.widget.TextView
                    assertEquals(Color.WHITE, native.currentTextColor)
                }
            } finally { main { host.release() } }
        }
    }

    @Test fun failedAppearanceClearsPendingParametersButKeepsTheCurrentDocument() {
        val context = application()
        requireNotNull(MarklineEngine.buildDocument(param())).use { original ->
            lateinit var view: MarklineView
            val done = CountDownLatch(1)
            main {
                view = MarklineView(context)
                view.mountDocument(original)
                view.setRelayoutHandler(object : MarklineRelayoutHandler {
                    override fun rebuild(document: MarklineDocument, maxWidth: Double, completion: (MarklineDocument?) -> Unit) = completion(null)
                    override fun rebuild(document: MarklineDocument, param: MarklineParam, completion: (MarklineDocument?) -> Unit) = completion(null)
                })
                view.updateAppearance(param(30f)) {
                    assertFalse(it)
                    assertSame(original, bound(view))
                    val field = MarklineView::class.java.getDeclaredField("pendingAppearance").apply { isAccessible = true }
                    assertNull(field.get(view))
                    done.countDown()
                }
            }
            try { await(done) } finally { main { view.release() } }
        }
    }

    @Test fun defaultBuildKeepsContentAndWidthAndChangesGeometryAndColors() {
        val context = application()
        val source = "A\u0000B paragraph whose source must survive the appearance update."
        requireNotNull(MarklineEngine.buildDocument(param(content = source))).use { original ->
            lateinit var view: MarklineView
            val done = CountDownLatch(1)
            main {
                view = MarklineView(context)
                view.mountDocument(original)
                assertNotNull(original.createSelectionEvent(4f, 8f, 4f, 8f, MarklineSelectionPhase.START))
                view.updateAppearance(param(30f, "must not replace source")) { accepted ->
                    assertEquals(Looper.getMainLooper(), Looper.myLooper())
                    assertTrue(accepted)
                    val current = bound(view)
                    assertEquals(source, current.param.content)
                    assertEquals(200.0, current.param.logicalMaxWidth(), 0.001)
                    assertEquals(30f, current.param.fontSize.size, 0f)
                    assertTrue(current.getHeight() > original.getHeight())
                    assertNull(current.createSelectionEvent(4f, 8f, 10f, 8f, MarklineSelectionPhase.CHANGE))
                    done.countDown()
                }
            }
            try { await(done) } finally { main { view.release() } }
        }
    }

    @Test fun sameGeometryThemeUpdateReplacesCommittedViewPixels() {
        val context = application()
        val initial = param(content = "Theme text")
        requireNotNull(MarklineEngine.buildDocument(initial)).use { original ->
            lateinit var view: MarklineView
            fun pixels(): IntArray {
                val bitmap = Bitmap.createBitmap(view.width, view.height, Bitmap.Config.ARGB_8888)
                view.draw(Canvas(bitmap))
                val result = IntArray(bitmap.width * bitmap.height)
                bitmap.getPixels(result, 0, bitmap.width, 0, 0, bitmap.width, bitmap.height)
                bitmap.recycle()
                return result
            }
            val done = CountDownLatch(1)
            main {
                view = MarklineView(context)
                view.mountDocument(original)
                view.layout(0, 0, (200 * screenDensity).toInt(), (100 * screenDensity).toInt())
                assertTrue(pixels().any { it == Color.RED })
                val next = MarklineParam(initial.content, initial.maxWidth, initial.fontSize,
                    foregroundColor = Color.BLUE, backgroundColor = Color.BLACK)
                view.updateAppearance(next) {
                    assertTrue(it)
                    val painted = pixels()
                    assertTrue(painted.any { color -> color == Color.BLUE })
                    assertTrue(painted.any { color -> color == Color.BLACK })
                    assertFalse(painted.any { color -> color == Color.RED })
                    assertEquals(original.getHeight(), bound(view).getHeight())
                    done.countDown()
                }
            }
            try { await(done) } finally { main { view.release() } }
        }
    }

    @Test fun widthChangeCarriesPendingAppearanceAndUsesParameterAwareHandler() {
        val context = application()
        requireNotNull(MarklineEngine.buildDocument(param())).use { original ->
            lateinit var view: MarklineView
            val requests = mutableListOf<MarklineParam>()
            val results = mutableListOf<(MarklineDocument?) -> Unit>()
            val done = CountDownLatch(2)
            main {
                view = MarklineView(context)
                view.mountDocument(original)
                view.setRelayoutHandler(object : MarklineRelayoutHandler {
                    override fun rebuild(document: MarklineDocument, logicalWidth: Double, completion: (MarklineDocument?) -> Unit) { fail("appearance lost during width rebuild") }
                    override fun rebuild(document: MarklineDocument, param: MarklineParam, completion: (MarklineDocument?) -> Unit) {
                        requests.add(param); results.add(completion)
                    }
                })
                view.updateAppearance(param(28f)) { assertFalse(it); done.countDown() }
                val width = (160 * screenDensity).toInt()
                view.layout(0, 0, width, 500)
                assertEquals(2, requests.size)
                assertEquals(28f, requests[1].fontSize.size, 0f)
                results[1](MarklineEngine.buildDocument(requests[1]))
                results[0](MarklineEngine.buildDocument(requests[0]))
            }
            try {
                // The width-only request has no public callback; flush its posted adoption first.
                main {
                    assertEquals(28f, bound(view).param.fontSize.size, 0f)
                    assertEquals(view.width.toDouble() / screenDensity, bound(view).param.logicalMaxWidth(), 0.01)
                    done.countDown()
                }
                await(done)
            } finally { main { view.release() } }
        }
    }

    @Test fun latestRequestWinsAndDuplicateResultsCannotCloseTheCurrentDocument() {
        val context = application()
        val handles = DocumentBuildSession.activeNativeDocumentHandlesForTesting()
        requireNotNull(MarklineEngine.buildDocument(param())).use { original ->
            lateinit var view: MarklineView
            val requests = mutableListOf<MarklineParam>()
            val results = mutableListOf<(MarklineDocument?) -> Unit>()
            val done = CountDownLatch(2)
            main {
                view = MarklineView(context)
                view.mountDocument(original)
                view.setRelayoutHandler(object : MarklineRelayoutHandler {
                    override fun rebuild(document: MarklineDocument, logicalWidth: Double, completion: (MarklineDocument?) -> Unit) { completion(null) }
                    override fun rebuild(document: MarklineDocument, param: MarklineParam, completion: (MarklineDocument?) -> Unit) {
                        requests.add(param); results.add(completion)
                    }
                })
                view.updateAppearance(param(20f)) { assertFalse(it); done.countDown() }
                view.updateAppearance(param(30f)) { assertTrue(it); done.countDown() }
                val latest = requireNotNull(MarklineEngine.buildDocument(requests[1]))
                results[1](latest)
                results[1](latest)
                results[0](MarklineEngine.buildDocument(requests[0]))
            }
            try {
                await(done)
                main { assertEquals(30f, bound(view).param.fontSize.size, 0f); assertTrue(bound(view).getHeight() > 0) }
                assertEquals(handles + 2, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
            } finally { main { view.release() } }
        }
        assertEquals(handles, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
    }

    @Test fun rejectedHandlerCannotCloseTheCurrentlyAdoptedDocument() {
        val context = application()
        requireNotNull(MarklineEngine.buildDocument(param())).use { original ->
            requireNotNull(MarklineEngine.buildDocument(param(24f))).use { replacement ->
                lateinit var view: MarklineView
                lateinit var result: (MarklineDocument?) -> Unit
                val done = CountDownLatch(1)
                main {
                    view = MarklineView(context)
                    view.mountDocument(original)
                    view.setRelayoutHandler(object : MarklineRelayoutHandler {
                        override fun rebuild(document: MarklineDocument, logicalWidth: Double, completion: (MarklineDocument?) -> Unit) { completion(null) }
                        override fun rebuild(document: MarklineDocument, param: MarklineParam, completion: (MarklineDocument?) -> Unit) { result = completion }
                    })
                    view.updateAppearance(param(30f)) { accepted ->
                        assertFalse(accepted)
                        assertSame(replacement, bound(view))
                        assertTrue(replacement.getHeight() > 0)
                        done.countDown()
                    }
                    assertTrue(view.adoptDocument(replacement))
                    result(replacement)
                }
                try { await(done) } finally { main { view.release() } }
            }
        }
    }

    @Test fun streamReplacementRejectsOutstandingAppearanceResult() {
        val context = application()
        requireNotNull(MarklineEngine.buildDocument(param())).use { original ->
            lateinit var view: MarklineView
            lateinit var request: MarklineParam
            lateinit var result: (MarklineDocument?) -> Unit
            val done = CountDownLatch(1)
            main {
                view = MarklineView(context)
                view.mountDocument(original)
                view.setRelayoutHandler(object : MarklineRelayoutHandler {
                    override fun rebuild(document: MarklineDocument, logicalWidth: Double, completion: (MarklineDocument?) -> Unit) { completion(null) }
                    override fun rebuild(document: MarklineDocument, param: MarklineParam, completion: (MarklineDocument?) -> Unit) { request = param; result = completion }
                })
                view.updateAppearance(param(30f)) { assertFalse(it); done.countDown() }
                assertTrue(view.applyStreamUpdate(MarklineStreamUpdate(1L, MarklineStreamRenderStatus.PUBLISHED, false,
                    requireNotNull(MarklineEngine.buildDocument(param(content = "New stream document"))))))
                result(MarklineEngine.buildDocument(request))
            }
            try { await(done); main { assertEquals("New stream document", bound(view).param.content) } }
            finally { main { view.release() } }
        }
    }

    @Test fun widthOnlyHandlerCannotSilentlyIgnoreAppearanceAndFailureKeepsDocument() {
        val context = application()
        requireNotNull(MarklineEngine.buildDocument(param())).use { original ->
            lateinit var view: MarklineView
            val done = CountDownLatch(1)
            main {
                view = MarklineView(context)
                view.mountDocument(original)
                view.setRelayoutHandler(object : MarklineRelayoutHandler {
                    override fun rebuild(document: MarklineDocument, logicalWidth: Double, completion: (MarklineDocument?) -> Unit) { fail("width-only handler cannot apply appearance") }
                })
                view.updateAppearance(param(30f)) { assertFalse(it); assertSame(original, bound(view)); done.countDown() }
            }
            try { await(done) } finally { main { view.release() } }
        }
    }

    @Test fun droppedQueuedUpdatesCompleteOnceAndOnlyLatestBuildIsAdopted() {
        val context = application()
        requireNotNull(MarklineEngine.buildDocument(param())).use { original ->
            lateinit var view: MarklineView
            val started = CountDownLatch(1)
            val unblock = CountDownLatch(1)
            val done = CountDownLatch(3)
            main {
                view = MarklineView(context)
                view.mountDocument(original)
                executor(view).execute(Runnable { started.countDown(); unblock.await(20, TimeUnit.SECONDS) })
            }
            await(started)
            try {
                main {
                    view.updateAppearance(param(20f)) { assertFalse(it); done.countDown() }
                    view.updateAppearance(param(24f)) { assertFalse(it); done.countDown() }
                    view.updateAppearance(param(30f)) { assertTrue(it); done.countDown() }
                }
                unblock.countDown()
                await(done)
                main { assertEquals(30f, bound(view).param.fontSize.size, 0f) }
            } finally { unblock.countDown(); main { view.release() } }
        }
    }

    @Test fun releaseRejectsAnOutstandingResultAndClosesOnlyItsNewDocument() {
        val context = application()
        val handles = DocumentBuildSession.activeNativeDocumentHandlesForTesting()
        requireNotNull(MarklineEngine.buildDocument(param())).use { original ->
            lateinit var view: MarklineView
            lateinit var result: (MarklineDocument?) -> Unit
            val done = CountDownLatch(1)
            main {
                view = MarklineView(context)
                view.mountDocument(original)
                view.setRelayoutHandler(object : MarklineRelayoutHandler {
                    override fun rebuild(document: MarklineDocument, logicalWidth: Double, completion: (MarklineDocument?) -> Unit) { completion(null) }
                    override fun rebuild(document: MarklineDocument, param: MarklineParam, completion: (MarklineDocument?) -> Unit) { result = completion }
                })
                view.updateAppearance(param(30f)) { assertFalse(it); done.countDown() }
                view.release()
                result(MarklineEngine.buildDocument(param(30f)))
            }
            await(done)
            assertTrue(original.getHeight() > 0)
            assertEquals(handles + 1, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
        }
        assertEquals(handles, DocumentBuildSession.activeNativeDocumentHandlesForTesting())
    }
}
