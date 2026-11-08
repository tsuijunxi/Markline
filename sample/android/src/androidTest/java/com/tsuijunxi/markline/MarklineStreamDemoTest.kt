package com.tsuijunxi.markline

import android.content.Intent
import android.app.Application
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.Switch
import android.widget.TextView
import android.widget.ImageView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.MarklinePlaybackView
import com.tsuijunxi.markline.api.MarklineInitializer
import com.tsuijunxi.markline.api.MarklineView
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineBlockContainerKind
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.native_.plugin.CustomImageView
import com.dd.plist.NSArray
import com.dd.plist.PropertyListParser
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklineStreamDemoTest {
    @Test fun nestedImageGalleryBuildsImagesAndTableOverflow() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext
        MarklineInitializer.init(context.applicationContext as Application)
        val fixtures = context.assets.open("plists/markline_production_gallery.plist").use {
            (PropertyListParser.parse(it) as NSArray).array.map { item -> item.toJavaObject(String::class.java) }
        }.filter { it.startsWith("## 图片嵌套：") }
        assertEquals(3, fixtures.size)
        fixtures.forEach { source ->
            val param = MarklineParam(source, MLSize(320F, android.util.TypedValue.COMPLEX_UNIT_DIP), MLSize(16F, android.util.TypedValue.COMPLEX_UNIT_DIP))
            requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
                val quote = source.startsWith("## 图片嵌套：正文与引用")
                val thumbnail = source.startsWith("## 图片嵌套：表格缩略图")
                val images = document.getCustomViewList().filterIsInstance<CustomImageView>()
                assertEquals(if (quote) 3 else 1, images.size)
                images.forEach { image ->
                    assertEquals(if (thumbnail) 90.0 else 320.0, image.getViewWidth(), 0.01)
                    assertEquals(if (thumbnail) 60.0 else 320.0 * 2 / 3, image.getViewHeight(), 0.01)
                }
                if (!quote) {
                    val table = document.getBlockContainers().single { it.kind == MarklineBlockContainerKind.TABLE }
                    if (!thumbnail) assertTrue(table.contentWidth > table.viewportWidth)
                }
            }
        }
    }
    @Test fun sampleMenuContainsOnlyTheRetainedDemos() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext
        val activity = instrumentation.startActivitySync(Intent(context, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MainActivity
        try {
            lateinit var titles: List<String>
            instrumentation.runOnMainSync {
                val menu = activity.findViewById<ViewGroup>(R.id.linearLayout)
                titles = (0 until menu.childCount).map { (menu.getChildAt(it) as TextView).text.toString() }
            }
            assertEquals(listOf("Markline 扩展语法", "Markline 生产样例集", "Markline 流式渲染"), titles)
            assertEquals(listOf("markline_extended_grammar.plist", "markline_production_gallery.plist"), activity.assets.list("plists")!!.sorted())
        } finally {
            instrumentation.runOnMainSync { activity.finish() }
        }
    }
    @Test fun receivingContinuesWhilePlaybackIsPausedAndResetClearsProgress() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        MarklineInitializer.init(instrumentation.targetContext.applicationContext as Application)
        val activity = instrumentation.startActivitySync(Intent(instrumentation.targetContext, MarklineStreamActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        fun descendants(view: View): List<View> = listOf(view) + if (view is ViewGroup) (0 until view.childCount).flatMap { descendants(view.getChildAt(it)) } else emptyList()
        fun views() = descendants(activity.window.decorView)
        fun button(title: String) = views().filterIsInstance<Button>().single { it.text.toString() == title }
        var failure: Throwable? = null
        fun onMain(block: () -> Unit) {
            instrumentation.runOnMainSync { try { block() } catch (error: Throwable) { failure = error } }
            failure?.let { throw it }
        }
        try {
            onMain {
                assertTrue(views().filterIsInstance<MarklinePlaybackView>().single().playbackEnabled)
                button("暂停播放").performClick()
                button("开始").performClick()
            }
            var finished = false
            val deadline = System.nanoTime() + 30_000_000_000L
            while (!finished && System.nanoTime() < deadline) {
                onMain { finished = views().filterIsInstance<TextView>().any { it.text.contains("接收完成") && it.text.contains("播放暂停") } }
                if (!finished) Thread.sleep(100)
            }
            assertTrue("Input did not finish independently of paused playback", finished)
            onMain {
                button("显示全部").performClick()
                assertTrue(views().filterIsInstance<MarklinePlaybackView>().single().isPlaybackComplete)
                views().filterIsInstance<android.widget.ScrollView>().single().scrollTo(0, 0)
            }
            var badgeMounted = false
            val mountDeadline = System.nanoTime() + 5_000_000_000L
            while (!badgeMounted && System.nanoTime() < mountDeadline) {
                onMain { badgeMounted = views().any { it.tag == "stream-demo-badge" } }
                if (!badgeMounted) Thread.sleep(100)
            }
            var hierarchy = ""
            onMain {
                hierarchy = views().joinToString("\n") { "${it.javaClass.simpleName}: ${it.width}x${it.height}, tag=${it.tag}, shown=${it.isShown}" }
            }
            assertTrue("Demo native badge must mount after the reveal layout is drawn:\n$hierarchy", badgeMounted)
            onMain {
                val badge = views().filterIsInstance<TextView>().single { it.tag == "stream-demo-badge" }
                assertEquals("原生状态标签", badge.text.toString())
                assertTrue(badge.width > 0 && badge.height > 0)
                val inner = views().filterIsInstance<MarklinePlaybackView>().single().contentView
                val documentField = MarklineView::class.java.getDeclaredField("document").apply { isAccessible = true }
                val document = documentField.get(inner) as MarklineDocument
                val attachment = document.getCustomViewList().single { it.getAndroidView(activity) === badge }
                assertTrue(attachment.getViewDepth() > 0)
                assertEquals(attachment.getViewHeight() * screenDensity, badge.baseline.toDouble(), 1.0)
                assertEquals((attachment.getViewHeight() + attachment.getViewDepth()) * screenDensity, badge.height.toDouble(), 1.0)
                assertTrue("Demo image must mount a native ImageView", views().any { it is ImageView })
                button("重置").performClick()
                val reset = views().filterIsInstance<MarklinePlaybackView>().single()
                assertFalse(reset.playbackPaused)
                assertFalse(views().filterIsInstance<TextView>().any { it.text.contains("接收完成") })
                assertFalse(views().any { it.tag == "stream-demo-badge" })
                views().filterIsInstance<Switch>().single { it.text == "平滑播放" }.performClick()
                assertFalse(reset.playbackEnabled)
            }
        } finally {
            instrumentation.runOnMainSync { activity.finish() }
        }
    }
}
