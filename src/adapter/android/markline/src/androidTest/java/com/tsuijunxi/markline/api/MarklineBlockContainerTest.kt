//
//  MarklineBlockContainerTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.view.BlockContainerView
import com.tsuijunxi.markline.native_.view.MarklineSelectionOverlay

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.util.TypedValue
import android.view.View
import android.view.MotionEvent
import android.os.SystemClock
import android.content.Context
import android.widget.FrameLayout
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.utils.screenDensity
import com.tsuijunxi.markline.native_.utils.IView
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklineBlockContainerTest {
    @Test
    fun failedMountTransactionPreservesCommittedChildrenAndPositions() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        instrumentation.runOnMainSync {
            val context = instrumentation.targetContext
            val host = FrameLayout(context)
            val graphics = Graphics2D(context)
            graphics.setRootView(host)
            val committed = MountTestView(View(context))
            val candidate = MountTestView(View(context))
            val draw = Graphics2D::class.java.getDeclaredMethod("drawView", IView::class.java, Double::class.javaObjectType, Double::class.javaObjectType)
            draw.isAccessible = true
            committed.setX(12.0)
            committed.setY(8.0)
            graphics.beginViewMountTransaction()
            draw.invoke(graphics, committed, 40.0, 20.0)
            assertEquals(0, host.childCount)
            graphics.finishViewMountTransaction(true)
            assertEquals(host, committed.native.parent)
            graphics.beginViewMountTransaction()
            committed.setX(90.0)
            committed.setY(50.0)
            draw.invoke(graphics, committed, 80.0, 40.0)
            draw.invoke(graphics, candidate, 20.0, 10.0)
            graphics.finishViewMountTransaction(false)
            assertEquals(1, host.childCount)
            assertEquals(host, committed.native.parent)
            assertEquals(12f, committed.native.translationX, 0f)
            assertEquals(8f, committed.native.translationY, 0f)
            assertEquals(kotlin.math.ceil(40.0 * screenDensity).toInt(), committed.native.layoutParams.width)
            assertEquals(null, candidate.native.parent)
            graphics.beginViewMountTransaction()
            graphics.finishViewMountTransaction(true)
            assertEquals(0, host.childCount)
        }
    }

    @Test
    fun rebindingViewportRejectsTheOldTapButAllowsANewOne() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(application)
        fun document(text: String) = requireNotNull(MarklineEngine.buildDocument(MarklineParam("```text\n$text\n```", MLSize(160f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))))
        val first = document("first line")
        val next = document("other line")
        try {
            instrumentation.runOnMainSync {
                var taps = 0
                val host = BlockContainerView(application, first, first.getBlockContainers().single(), { _, _ -> taps++ }, {})
                val width = (160f * screenDensity).toInt()
                val height = (100f * screenDensity).toInt()
                host.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
                host.layout(0, 0, width, height)
                val time = SystemClock.uptimeMillis()
                fun touch(action: Int, elapsed: Long) {
                    val event = MotionEvent.obtain(time, time + elapsed, action, 10f, 10f, 0)
                    try { host.scrollView.onTouchEvent(event) } finally { event.recycle() }
                }
                touch(MotionEvent.ACTION_DOWN, 0)
                host.bind(next, next.getBlockContainers().single())
                touch(MotionEvent.ACTION_UP, 10)
                assertEquals(0, taps)
                touch(MotionEvent.ACTION_DOWN, 20)
                touch(MotionEvent.ACTION_UP, 30)
                assertEquals(1, taps)
            }
        } finally { first.close(); next.close() }
    }

    @Test
    fun wideCodeAndTablePublishAndMountNativeHosts() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val application = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(application)

        val content = """
            ```text
            this code line is deliberately much wider than the viewport so it must scroll
            ```

            | Name | Platform | Parser | Layout | Event handling | Long description |
            | --- | --- | --- | --- | --- | --- |
            | Markline | iOS | md4c callbacks | RenderTree | click, selection, scroll | This cell is intentionally long so the table must preserve its full content width and allow horizontal scrolling. |
            | Markline | Android | md4c callbacks | RenderTree | click, selection, scroll | Android consumes the same C++ block container plan through a native viewport host. |
            | Markdown engine | Cross-platform | CommonMark extensions | native viewport host | link and accessibility | The table should remain readable while the surrounding document keeps its normal vertical scroll behavior. |

            After the horizontally scrolling content, selection continues in document source order.
        """.trimIndent()
        val document = MarklineEngine.buildDocument(MarklineParam(content, MLSize(160f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
        assertNotNull(document)
        document ?: return
        document.use { document ->

        val hosts = document.getBlockContainers()
        assertEquals(setOf(MarklineBlockContainerKind.CODE_BLOCK, MarklineBlockContainerKind.TABLE), hosts.map { it.kind }.toSet())
        hosts.forEach { host ->
            assertTrue(host.horizontallyScrollable)
            assertTrue(host.contentWidth > host.viewportWidth)
            assertTrue(document.getAccessibilityNodes().any { it.blockContainerIdentifier == host.identifier })
        }

        hosts.forEach { host ->
            val bitmap = Bitmap.createBitmap(kotlin.math.ceil(host.contentWidth * screenDensity).toInt(), kotlin.math.ceil(host.contentHeight * screenDensity).toInt(), Bitmap.Config.ARGB_8888)
            val graphics = Graphics2D(application)
            // Graphics2D keeps weak references; the paint caller owns these objects.
            val root = FrameLayout(application)
            val canvas = Canvas(bitmap)
            graphics.setRootView(root)
            graphics.setCanvas(canvas)
            graphics.beginViewMountTransaction()
            val publishable = document.paintBlockContainer(host.index, graphics)
            graphics.finishViewMountTransaction(publishable)
            assertTrue("${host.kind} block container plan must publish", publishable)
            assertEquals(bitmap.width, canvas.width)
            assertEquals(0, root.childCount)
            assertTrue("${host.kind} block container plan must draw visible pixels", bitmapHasVisiblePixels(bitmap))
            graphics.releaseCommittedTextBitmap()
            bitmap.recycle()
        }

        val firstHost = hosts.first()
        val pointX = firstHost.x + minOf(8f, firstHost.viewportWidth * 0.25f)
        val pointY = firstHost.y + minOf(8f, firstHost.viewportHeight * 0.25f)
        val selection = document.createSelectionEvent(pointX, pointY, pointX, pointY, MarklineSelectionPhase.START)
        assertNotNull(selection)
        selection ?: return
        assertEquals(firstHost.identifier, selection.snapshot.startPosition.blockContainerIdentifier)
        assertEquals(firstHost.identifier, selection.snapshot.endPosition.blockContainerIdentifier)
        assertTrue(selection.snapshot.fragments.all { it.blockContainerIdentifier == firstHost.identifier })
        assertNotNull(document.createSelectionEvent(pointX, pointY, pointX + firstHost.viewportWidth * 2f, pointY, MarklineSelectionPhase.CHANGE))
        assertNotNull(document.createSelectionEvent(pointX, pointY, pointX, pointY, MarklineSelectionPhase.CANCEL))

        val tableHost = hosts.first { it.kind == MarklineBlockContainerKind.TABLE }
        val outsideOffset = content.indexOf("After the horizontally")
        val outsideNode = document.getAccessibilityNodes()
            .filter {
                it.blockContainerIdentifier.isNullOrEmpty() &&
                    it.sourceStart <= outsideOffset &&
                    it.sourceEnd > outsideOffset
            }
            .sortedBy { it.width * it.height }
            .firstOrNull()
        assertNotNull(outsideNode)
        outsideNode ?: return
        val crossHostSelection = document.createSelectionEvent(
            tableHost.x + minOf(8f, tableHost.viewportWidth * 0.25f),
            tableHost.y + minOf(8f, tableHost.viewportHeight * 0.25f),
            outsideNode.x + outsideNode.width * 0.5f,
            outsideNode.y + outsideNode.height * 0.5f,
            MarklineSelectionPhase.START)
        assertNotNull(crossHostSelection)
        crossHostSelection ?: return
        assertEquals(tableHost.identifier, crossHostSelection.snapshot.startPosition.blockContainerIdentifier)
        assertTrue(crossHostSelection.snapshot.endPosition.blockContainerIdentifier.isEmpty())
        assertTrue(crossHostSelection.snapshot.fragments.any { it.blockContainerIdentifier == tableHost.identifier })
        assertTrue(crossHostSelection.snapshot.fragments.any { it.blockContainerIdentifier.isEmpty() })
        assertNotNull(document.createSelectionEvent(
            crossHostSelection.anchorPoint.x, crossHostSelection.anchorPoint.y,
            crossHostSelection.focusPoint.x, crossHostSelection.focusPoint.y,
            MarklineSelectionPhase.CANCEL))

        instrumentation.runOnMainSync {
            val view = MarklineView(application)
            view.mountDocument(document)
            assertEquals(hosts.size + 1, view.childCount)
            val overlay = view.getChildAt(view.childCount - 1)
            assertTrue(overlay is MarklineSelectionOverlay)
            val width = (160f * application.resources.displayMetrics.density).toInt()
            view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED))
            view.layout(0, 0, view.measuredWidth, view.measuredHeight)
            assertEquals(view.width, overlay.width)
            assertEquals(view.height, overlay.height)
            hosts.forEachIndexed { index, host ->
                val hostView = view.getChildAt(index) as BlockContainerView
                val contentView = hostView.scrollView.getChildAt(0)
                assertEquals(kotlin.math.ceil(host.contentWidth * screenDensity).toInt(), contentView.width)
                assertEquals(kotlin.math.ceil(host.viewportHeight * screenDensity).toInt(), contentView.height)
            }
        }
        }
    }

    private fun bitmapHasVisiblePixels(bitmap: Bitmap): Boolean {
        val row = IntArray(bitmap.width)
        for (y in 0 until bitmap.height) {
            bitmap.getPixels(row, 0, bitmap.width, 0, y, bitmap.width, 1)
            if (row.any { pixel -> pixel ushr 24 != 0 }) return true
        }
        return false
    }
}

private class MountTestView(val native: View) : IView {
    override fun setX(x: Double) { native.translationX = x.toFloat() }
    override fun setY(y: Double) { native.translationY = y.toFloat() }
    override fun getViewWidth(): Double = 40.0
    override fun getViewHeight(): Double = 20.0
    override fun getViewDepth(): Double = 0.0
    override fun getAndroidView(context: Context): View = native
    override fun paintAndroidView(graphics2D: Graphics2D) = Unit
}
