//
//  MarklineAccessibilityReadingTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.util.TypedValue
import android.view.View
import android.view.accessibility.AccessibilityNodeInfo
import android.widget.ImageView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import androidx.core.view.accessibility.AccessibilityNodeInfoCompat
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklineAccessibilityReadingTest {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private val context get() = instrumentation.targetContext
    private fun main(block: () -> Unit) {
        var failure: Throwable? = null
        instrumentation.runOnMainSync { try { block() } catch (error: Throwable) { failure = error } }
        failure?.let { throw it }
    }
    private fun build(source: String, style: MarklineStyle = MarklineStyle()): MarklineDocument {
        MarklineInitializer.init(context.applicationContext as Application)
        return requireNotNull(MarklineEngine.buildDocument(MarklineParam(source, MLSize(200f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), layoutStyle = style)))
    }
    private fun entries(view: MarklineView): List<Pair<Int, AccessibilityNodeInfo>> {
        val helper = MarklineView::class.java.getDeclaredField("accessibilityHelper").let { it.isAccessible = true; it.get(view) }
        val ids = mutableListOf<Int>()
        helper.javaClass.getDeclaredMethod("getVisibleVirtualViews", MutableList::class.java).let { it.isAccessible = true; it.invoke(helper, ids) }
        return ids.map { it to requireNotNull(view.accessibilityNodeProvider.createAccessibilityNodeInfo(it)) }
    }
    private fun paint(view: MarklineView, document: MarklineDocument) {
        val width = (document.getWidth().coerceAtLeast(1) * screenDensity).toInt()
        val height = (document.getHeight().coerceAtLeast(1) * screenDensity).toInt()
        view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
        view.layout(0, 0, width, height)
        val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
        view.draw(Canvas(bitmap)); bitmap.recycle()
        view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
        view.layout(0, 0, width, height)
    }

    @Test fun styledAndRTLTextIsGroupedInLogicalOrderAroundLinks() {
        build("Hello **bold** 中文 é שלום עולם.").use { document ->
            val nodes = document.getAccessibilityNodes().filter { !it.label.isNullOrEmpty() }
            assertEquals(1, nodes.size)
            assertEquals("Hello bold 中文 é שלום עולם.", nodes.single().label)
            assertEquals(MarklineAccessibilityRole.PARAGRAPH, nodes.single().role)
        }
        build("Before [שלום עולם](https://example.com) after.").use { document ->
            val nodes = document.getAccessibilityNodes().filter { !it.label.isNullOrEmpty() }
            assertEquals(listOf("Before ", "שלום עולם", " after."), nodes.map { it.label })
            assertEquals(MarklineAccessibilityRole.LINK, nodes[1].role)
        }
    }

    @Test fun eachNodeQueryReadsOneCurrentProjectionAndHitTestingKeepsTopmostTarget() {
        build("[First](https://example.com/first)\n\n[Second](https://example.com/second)").use { document ->
            main {
                var projected = document.getAccessibilityNodes().filter { it.role == MarklineAccessibilityRole.LINK }
                assertEquals(2, projected.size)
                var reads = 0
                val helper = MarklineAccessibilityHelper(View(context), { reads++; projected }, { _, _, _ -> false })
                val ids = mutableListOf<Int>()
                helper.javaClass.getDeclaredMethod("getVisibleVirtualViews", MutableList::class.java).invoke(helper, ids)
                assertEquals(2, ids.size)
                val populate = helper.javaClass.getDeclaredMethod("onPopulateNodeForVirtualView", Integer.TYPE, AccessibilityNodeInfoCompat::class.java)
                val info = AccessibilityNodeInfoCompat.obtain()
                try {
                    reads = 0
                    populate.invoke(helper, ids[1], info)
                    assertEquals(1, reads)
                    assertEquals("Second", info.contentDescription.toString())

                    projected = projected.map { it.copy(label = "Updated " + it.label, x = 0f, y = 0f, width = 100f, height = 20f) }
                    reads = 0
                    populate.invoke(helper, ids[1], info)
                    assertEquals(1, reads)
                    assertEquals("Updated Second", info.contentDescription.toString())

                    reads = 0
                    val hit = helper.javaClass.getDeclaredMethod("getVirtualViewAt", java.lang.Float.TYPE, java.lang.Float.TYPE)
                        .invoke(helper, 10 * screenDensity, 10 * screenDensity)
                    assertEquals(ids[1], hit)
                    assertEquals(1, reads)
                } finally { info.recycle() }
            }
        }
    }

    @Test fun providerExposesHeadingAndCheckedTaskWithoutCheckboxGlyphInTheLabel() {
        build("## Heading\n\n- [x] Ship release\n- [ ] Next task").use { document ->
            main {
                val view = MarklineView(context); view.bindMarklineDocument(document)
                val info = entries(view).map { it.second }
                assertTrue(info.first { it.contentDescription == "Heading" }.isHeading)
                val checked = info.first { it.contentDescription == "Ship release" }
                assertTrue(checked.isCheckable); assertTrue(checked.isChecked)
                assertFalse(info.first { it.contentDescription == "Next task" }.isChecked)
                view.release()
            }
        }
    }

    @Test fun codeCopyControlAndCodeBodyHaveDistinctReadingTargetsWithoutRealChildConflicts() {
        val body = "int value = 123456789; // repeated words repeated words\nreturn value;\n"
        build("```cpp\n$body```", MarklineStyle(showsCodeBlockCopyButton = true, wrapsCodeBlockLines = true)).use { document ->
            val intent = Intent().setClassName(instrumentation.context.packageName, MarklineSelectionTestActivity::class.java.name).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            val activity = instrumentation.startActivitySync(intent)
            lateinit var view: MarklineView
            main { view = MarklineView(activity); view.bindMarklineDocument(document); activity.setContentView(view) }
            instrumentation.waitForIdleSync()
            try { main {
                val host = requireNotNull(view.accessibilityNodeProvider.createAccessibilityNodeInfo(-1))
                assertEquals(2, host.childCount)
                val info = entries(view)
                assertEquals(2, info.size)
                val button = info.first { it.second.contentDescription == "Copy complete code" }
                assertEquals("android.widget.Button", button.second.className.toString())
                assertEquals(body, info.last().second.contentDescription.toString())
                assertTrue(view.accessibilityNodeProvider.performAction(button.first, AccessibilityNodeInfo.ACTION_CLICK, null))
                val clipboard = activity.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
                assertEquals(body, clipboard.primaryClip?.getItemAt(0)?.text.toString())
                assertTrue(view.accessibilityNodeProvider.performAction(info.last().first, AccessibilityNodeInfo.ACTION_COPY, null))
            } } finally { main { view.release(); activity.finish() } }
        }
    }

    @Test fun replacementNeverReusesOldVirtualIdsForTheNewLink() {
        build("[Same](https://example.com/old)").use { first ->
            build("[Same](https://example.com/new)").use { next ->
                main {
                    val view = MarklineView(context); view.bindMarklineDocument(first)
                    var activations = 0
                    view.setListener(object : MarklineViewListener {
                        override fun onEvent(view: MarklineView, event: MarklineEvent): MarklineEventDisposition { activations++; return MarklineEventDisposition.HANDLED }
                    })
                    val provider = view.accessibilityNodeProvider
                    val old = entries(view).single().first
                    view.bindMarklineDocument(next)
                    val current = entries(view).single().first
                    assertNotEquals(old, current)
                    assertFalse(provider.performAction(old, AccessibilityNodeInfo.ACTION_CLICK, null))
                    assertEquals(0, activations)
                    assertTrue(provider.performAction(current, AccessibilityNodeInfo.ACTION_CLICK, null))
                    assertEquals(1, activations)
                    view.release()
                }
            }
        }
    }

    @Test fun failedImageReplacesItsImageTargetWithOneRetryActionAndInvalidatesOldActions() {
        var callback: IImageLoader.ILoadResult? = null
        val oldLoader = MarklineEngine.getImageLoader()
        var requests = 0
        MarklineEngine.registerImageLoader(object : IImageLoader {
            override fun load(imageview: ImageView, url: String, result: IImageLoader.ILoadResult?) { requests++; callback = result }
        })
        try {
            build("![Description](https://example.com/reading-retry.png)").use { document ->
                lateinit var view: MarklineView
                var imageId = 0
                main { view = MarklineView(context); view.bindMarklineDocument(document); paint(view, document); imageId = entries(view).single().first }
                requireNotNull(callback).onLoadFailed()
                main {
                    val retry = entries(view).single()
                    assertTrue(retry.second.contentDescription.contains("Description"))
                    assertEquals("android.widget.Button", retry.second.className.toString())
                    val provider = view.accessibilityNodeProvider
                    assertFalse(provider.performAction(imageId, AccessibilityNodeInfo.ACTION_CLICK, null))
                    val count = requests
                    assertTrue(provider.performAction(retry.first, AccessibilityNodeInfo.ACTION_CLICK, null))
                    assertFalse(provider.performAction(retry.first, AccessibilityNodeInfo.ACTION_CLICK, null))
                    assertEquals(count + 1, requests)
                    view.release()
                }
            }
        } finally {
            if (oldLoader != null) MarklineEngine.registerImageLoader(oldLoader)
            else MarklineEngine::class.java.getDeclaredField("imageLoaderFactory").let { it.isAccessible = true; it.set(null, null) }
        }
    }

    @Test fun decorativeImagesDoNotReadTheirURLs() {
        build("![Diagram](https://example.com/diagram.png)\n\n![](https://example.com/decorative.png)").use { document ->
            assertEquals(listOf("Diagram"), document.getAccessibilityNodes().filter { !it.label.isNullOrEmpty() }.map { it.label })
        }
    }
}
