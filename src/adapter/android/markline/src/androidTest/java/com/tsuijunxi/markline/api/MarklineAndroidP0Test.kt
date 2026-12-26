package com.tsuijunxi.markline.api

import android.content.Context
import android.view.View
import android.view.accessibility.AccessibilityManager
import android.widget.FrameLayout
import androidx.customview.widget.ExploreByTouchHelper
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.utils.IView
import com.tsuijunxi.markline.native_.view.MarklineAccessibilityHelper
import org.junit.Assert.*
import org.junit.Assume.assumeFalse
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklineAndroidP0Test {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()
    private val context get() = instrumentation.targetContext
    private fun main(block: () -> Unit) {
        var failure: Throwable? = null
        instrumentation.runOnMainSync { try { block() } catch (error: Throwable) { failure = error } }
        failure?.let { throw it }
    }
    private class Host(context: Context) : FrameLayout(context) {
        var moves = 0
        override fun bringChildToFront(child: View) { moves++; super.bringChildToFront(child) }
    }
    private class Attachment(private val view: View) : IView {
        override fun setX(x: Double) { view.translationX = x.toFloat() }
        override fun setY(y: Double) { view.translationY = y.toFloat() }
        override fun getViewWidth() = 12.0
        override fun getViewHeight() = 10.0
        override fun getViewDepth() = 0.0
        override fun getAndroidView(context: Context) = view
        override fun paintAndroidView(graphics2D: Graphics2D) {}
    }
    private fun mount(graphics: Graphics2D, vararg elements: Attachment) {
        graphics.beginViewMountTransaction()
        elements.forEach { graphics.record(19, it, null) }
        graphics.finishViewMountTransaction(true)
    }
    @Test fun unchangedOrderSkipsMovesButReordersAndNewOverlaysAreReconciled() = main {
        val host = Host(context)
        val background = View(context); host.addView(background)
        val a = View(context); val b = View(context)
        val first = Attachment(a); val second = Attachment(b)
        val graphics = Graphics2D(context); graphics.setRootView(host)
        mount(graphics, first, second)
        assertEquals(0, host.moves)
        mount(graphics, first, second)
        assertEquals(0, host.moves)
        mount(graphics, second, first)
        assertEquals(2, host.moves)
        assertSame(b, host.getChildAt(1)); assertSame(a, host.getChildAt(2))
        val overlay = View(context); host.addView(overlay)
        mount(graphics, second, first)
        assertEquals(4, host.moves)
        assertSame(overlay, host.getChildAt(1))
        assertSame(b, host.getChildAt(2)); assertSame(a, host.getChildAt(3))
        mount(graphics, first)
        assertEquals(4, host.moves); assertNull(b.parent)
        graphics.clearMountedViews()
        assertEquals(2, host.childCount); assertSame(overlay, host.getChildAt(1))
    }
    @Test fun rejectedMountDoesNotChangeAttachedOrder() = main {
        val host = Host(context)
        val a = View(context); val b = View(context)
        val first = Attachment(a); val second = Attachment(b)
        val graphics = Graphics2D(context); graphics.setRootView(host)
        mount(graphics, first, second)
        graphics.beginViewMountTransaction()
        graphics.record(19, second, null); graphics.record(19, first, null)
        graphics.finishViewMountTransaction(false)
        assertEquals(0, host.moves)
        assertSame(a, host.getChildAt(0)); assertSame(b, host.getChildAt(1))
        graphics.clearMountedViews()
    }
    private fun node() = MarklineAccessibilityNode(nodeId = 1, targetIdentifier = 1,
        parentId = -1, snapshotRevision = 1, role = MarklineAccessibilityRole.TEXT,
        x = 0f, y = 0f, width = 50f, height = 20f, sourceStart = 0, sourceEnd = 4,
        interactive = false, url = null, label = "Text", children = emptyList(), actions = emptyList())
    private fun ids(helper: MarklineAccessibilityHelper): List<Int> {
        val result = mutableListOf<Int>()
        helper.javaClass.getDeclaredMethod("getVisibleVirtualViews", MutableList::class.java)
            .apply { isAccessible = true }.invoke(helper, result)
        return result
    }
    @Test fun dormantRefreshDefersProjectionAndPublicationStillInvalidatesOldIds() = main {
        val manager = context.getSystemService(Context.ACCESSIBILITY_SERVICE) as AccessibilityManager
        assumeFalse(manager.isEnabled)
        var reads = 0; var publication = 1L
        val helper = MarklineAccessibilityHelper(View(context), { reads++; listOf(node()) }, { _, _, _ -> false }, { publication })
        helper.refresh(); helper.refresh()
        assertEquals(0, reads)
        val old = ids(helper).single(); assertEquals(1, reads)
        publication++
        helper.refresh(); assertEquals(1, reads)
        assertNotEquals(old, ids(helper).single()); assertEquals(2, reads)
    }
    @Test fun keyboardFocusKeepsEagerRefreshAndIsClearedForMissingNodes() = main {
        val host = View(context); host.isFocusableInTouchMode = true
        var reads = 0; var visible = true; var publication = 1L
        val helper = MarklineAccessibilityHelper(host, { reads++; if (visible) listOf(node()) else emptyList() }, { _, _, _ -> false }, { publication })
        val id = ids(helper).single()
        assertTrue(helper.requestKeyboardFocusForVirtualView(id))
        reads = 0
        helper.refresh(); assertTrue(reads > 0)
        visible = false; publication++
        helper.refresh()
        assertEquals(ExploreByTouchHelper.INVALID_ID, helper.keyboardFocusedVirtualViewId)
    }
}
