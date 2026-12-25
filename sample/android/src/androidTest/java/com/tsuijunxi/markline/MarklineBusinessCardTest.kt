//
//  MarklineBusinessCardTest.kt
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.content.Intent
import android.app.Application
import java.io.File
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.HorizontalScrollView
import android.widget.ImageView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.*
import android.util.TypedValue
import android.widget.FrameLayout
import android.view.MotionEvent
import android.os.SystemClock
import java.io.FileOutputStream
import android.graphics.Bitmap
import android.graphics.Color
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklineBusinessCardTest {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private fun views(root: View): List<View> = listOf(root) +
        if (root is ViewGroup) (0 until root.childCount).flatMap { views(root.getChildAt(it)) } else emptyList()
    private fun main(block: () -> Unit) = instrumentation.runOnMainSync(block)
    private fun await(message: String, condition: () -> Boolean) {
        val deadline = System.nanoTime() + 15_000_000_000L
        while (System.nanoTime() < deadline) {
            var ready = false
            main { ready = condition() }
            if (ready) return
            Thread.sleep(25)
        }
        fail(message)
    }
    @Test fun containerBodyHasNativeSourceGeometryAndCrossBoundarySelection() {
        main { MarklineEngine.init(instrumentation.targetContext.applicationContext as Application) }
        var capturedContext: CustomElementContext? = null
        val document = requireNotNull(MarklineEngine.buildDocument(MarklineParam(
            "Before paragraph.\n\n<card id=\"trip\">\n\n<business-owned-structure />\n\n</card>\n\nAfter paragraph.",
            MLSize(320f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP),
            customElements = listOf(CustomElementRegistration(CustomElementKey.tag("card"), CustomElementProvider(declaration = {
                CustomElementDeclaration(markdownIdentifier = "body", markdownSource = "## Inside heading\n\n正文 **粗体** &amp; `code`.")
            }) { _, context ->
                capturedContext = context
                val body = context.measureMarkdown(context.maximumWidth - 32)
                PreparedCustomElement.hosted(CustomElementSize(context.maximumWidth, 40 + body.height + 50), CustomElementRect(16.0, 40.0, body.width, body.height)) { host, _, _ -> FrameLayout(host) }
            }, CustomElementStructure.MarkdownContainer))
        )))
        try {
            val before = document.findText("Before paragraph.").single()
            val body = document.findText("正文 粗体 & code.").single()
            val after = document.findText("After paragraph.").single()
            assertTrue(body.fragments.first().x >= 16)
            assertTrue(body.startPosition.sourceRegionIdentifier.endsWith("/body"))
            assertEquals("## Inside heading\n\n".toByteArray(Charsets.UTF_8).size, body.startPosition.sourceRegionOffset)
            try { requireNotNull(capturedContext).measureMarkdown(100.0); fail("Retained layout context remained callable") }
            catch (_: IllegalStateException) { /* Contexts must not outlive the synchronous layout callback. */ }
            val first = before.fragments.first(); val last = after.fragments.last()
            val start = document.createSelectionEvent(first.x, first.y + first.height / 2, first.x, first.y + first.height / 2, MarklineSelectionPhase.START)
            assertNotNull(start)
            val selected = requireNotNull(document.createSelectionEvent(first.x, first.y + first.height / 2, last.x + last.width, last.y + last.height / 2, MarklineSelectionPhase.CHANGE)).selectedText
            assertTrue(selected.contains("Inside heading"))
            assertTrue(selected.contains("正文 粗体 & code."))
            assertTrue(selected.contains("After paragraph."))
            assertFalse(selected.contains("card"))
            assertFalse(selected.contains("[图片]"))
        } finally { document.close() }
    }

    @Test fun sameDocumentCardScrollsImagesAndRelayoutsAfterActions() {
        val context = instrumentation.targetContext
        val activity = instrumentation.startActivitySync(Intent(context, MarklineBusinessCardActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MarklineBusinessCardActivity
        val root = activity.window.decorView
        fun markdown() = views(root).filterIsInstance<MarklineView>()
        fun button(text: String) = views(root).filterIsInstance<Button>().firstOrNull { it.text.toString() == text }
        try {
            await("Single document and native chrome did not mount") { markdown().size == 1 && button("展开正文") != null }
            await("Native chrome did not finish layout") {
                views(root).filterIsInstance<HorizontalScrollView>().single().width > 0
            }
            Thread.sleep(150) // Let the native children and text RenderNode reach the same presented frame.
            instrumentation.uiAutomation.takeScreenshot()?.let { bitmap ->
                var bodyPixels = 0
                main {
                    val host = views(root).single { it.javaClass.simpleName == "CustomContainerChromeView" }
                    val location = IntArray(2); host.getLocationOnScreen(location)
                    val density = context.resources.displayMetrics.density
                    val top = (location[1] + 156 * density).toInt().coerceIn(0, bitmap.height)
                    val bottom = (location[1] + host.height - 76 * density).toInt().coerceIn(top, bitmap.height)
                    for (y in top until bottom step 2) for (x in (location[0] + 20).coerceAtLeast(0) until (location[0] + host.width - 20).coerceAtMost(bitmap.width) step 2) {
                        val pixel = bitmap.getPixel(x, y)
                        if (Color.red(pixel) < 100 && Color.green(pixel) < 100 && Color.blue(pixel) < 100) ++bodyPixels
                    }
                }
                assertTrue("Native chrome hid the engine-painted body", bodyPixels > 100)
                FileOutputStream(File(context.cacheDir, "same-document-card.png")).use { bitmap.compress(Bitmap.CompressFormat.PNG, 100, it) }
                bitmap.recycle()
            }
            var collapsedHeight = 0
            main {
                val documentView = markdown().single()
                assertTrue(documentView.selectAllText())
                val selected = documentView.selectedText
                val before = selected.indexOf("这段文字属于同一份")
                val inside = selected.indexOf("周末山野计划")
                val after = selected.indexOf("卡片后的正文")
                assertTrue("Copy must cross container boundaries in source order: $selected", before >= 0 && inside > before && after > inside)
                assertFalse(selected.contains("business-card"))
                assertFalse(selected.contains("[图片]"))
                documentView.cancelSelection()
                val chromeHost = views(root).single { it.javaClass.simpleName == "CustomContainerChromeView" }
                val density = context.resources.displayMetrics.density
                val now = SystemClock.uptimeMillis()
                val touch = MotionEvent.obtain(now, now, MotionEvent.ACTION_DOWN, 20f * density, 160f * density, 0)
                assertFalse("Container body gestures must reach the document", chromeHost.dispatchTouchEvent(touch))
                touch.recycle()
                collapsedHeight = documentView.height
                val gallery = views(root).filterIsInstance<HorizontalScrollView>().single()
                assertEquals(3, views(gallery).filterIsInstance<ImageView>().count { it.drawable != null })
                assertTrue(gallery.getChildAt(0).width > gallery.width)
                gallery.scrollTo(gallery.getChildAt(0).width, 0)
                assertTrue(gallery.scrollX > 0)
                button("收藏")!!.performClick()
                assertNotNull(button("已收藏"))
                button("展开正文")!!.performClick()
            }
            await("Expanded body did not resize the outer document") {
                markdown().size == 1 && markdown().first().height > collapsedHeight && button("收起正文") != null
            }
            main { assertNotNull("Business state must survive document replacement", button("已收藏")); button("收起正文")!!.performClick() }
            await("Collapsed body did not restore the outer document height") {
                markdown().size == 1 && markdown().first().height == collapsedHeight && button("展开正文") != null
            }
        } finally { main { activity.finish() } }
    }
}
