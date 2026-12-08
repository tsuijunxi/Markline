//
//  MarklineStreamDemoTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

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
    @Test fun followingRetargetsSmoothlyAndPreservesTheReadersPosition() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        MarklineInitializer.init(instrumentation.targetContext.applicationContext as Application)
        val activity = instrumentation.startActivitySync(Intent(instrumentation.targetContext, MarklineStreamActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        lateinit var scroll: StreamDemoScrollView
        lateinit var body: View
        lateinit var profile: View
        val positions = mutableListOf<Int>()
        fun main(block: () -> Unit) {
            var failure: Throwable? = null
            instrumentation.runOnMainSync { try { block() } catch (error: Throwable) { failure = error } }
            failure?.let { throw it }
        }
        fun awaitBottom() {
            var reached = false
            val deadline = System.nanoTime() + 5_000_000_000L
            while (!reached && System.nanoTime() < deadline) {
                main { reached = scroll.scrollY > 0 && scroll.scrollY == scroll.getChildAt(0).height - scroll.height }
                if (!reached) Thread.sleep(20)
            }
            assertTrue("Following must settle at the latest layout's bottom", reached)
        }
        try {
            main {
                scroll = StreamDemoScrollView(activity)
                profile = View(activity)
                body = View(activity)
                val column = android.widget.LinearLayout(activity).apply { orientation = android.widget.LinearLayout.VERTICAL }
                column.addView(profile, ViewGroup.LayoutParams(300, 80))
                column.addView(body, ViewGroup.LayoutParams(300, 3000))
                scroll.body = body
                scroll.addView(column)
                scroll.setOnScrollChangeListener { _, _, y, _, _ -> positions.add(y) }
                activity.setContentView(scroll, ViewGroup.LayoutParams(300, 400))
            }
            awaitBottom()
            var previous = 0
            main {
                previous = scroll.scrollY
                positions.clear()
                body.layoutParams = body.layoutParams.apply { height += 120 }
            }
            Thread.sleep(40)
            awaitBottom()
            main {
                assertTrue("A growing target must have intermediate scroll positions", positions.any { it > previous && it < previous + 120 })
                val down = android.view.MotionEvent.obtain(0, 0, android.view.MotionEvent.ACTION_DOWN, 20f, 20f, 0)
                scroll.dispatchTouchEvent(down); down.recycle()
                scroll.scrollTo(0, scroll.scrollY - 400)
                val cancel = android.view.MotionEvent.obtain(0, 10, android.view.MotionEvent.ACTION_CANCEL, 20f, 20f, 0)
                scroll.dispatchTouchEvent(cancel); cancel.recycle()
                previous = scroll.scrollY
                body.layoutParams = body.layoutParams.apply { height += 120 }
            }
            Thread.sleep(250)
            main {
                assertEquals("Reading above the bottom must disable automatic following", previous, scroll.scrollY)
                profile.layoutParams = profile.layoutParams.apply { height += 60 }
            }
            Thread.sleep(150)
            main { assertEquals("Diagnostic height changes must preserve the body's screen position", previous + 60, scroll.scrollY) }
        } finally {
            main { activity.finish() }
        }
    }

    @Test fun emojiPunctuationAndTaskMarkersCanBePublished() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineInitializer.init(context)
        val sources = listOf("😀🎉✅。下一句", "😀，继续阅读。", "- [x] 完成\n- [ ] 待办", "👩‍💻。继续阅读")
        for (source in sources) {
            val param = MarklineParam(source, MLSize(320F, android.util.TypedValue.COMPLEX_UNIT_DIP), MLSize(16F, android.util.TypedValue.COMPLEX_UNIT_DIP))
            requireNotNull(MarklineEngine.buildDocument(param)) { "Cannot publish $source" }.use { document ->
                val query = if (source.contains("完成")) "待办" else if (source.contains("下一句")) "下一句" else "继续阅读"
                assertTrue("Text after the symbol must remain searchable: $source", document.findText(query).isNotEmpty())
            }
        }
    }

    @Test fun everySharedDemoChunkAndFinalRevisionCanBePublished() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        MarklineInitializer.init(instrumentation.targetContext.applicationContext as Application)
        val errors = java.util.concurrent.CopyOnWriteArrayList<String>()
        val listener = object : com.tsuijunxi.markline.api.OnParseErrorListener {
            override fun onParseError(parseContent: String, errorMsg: String) { errors.add(errorMsg) }
        }
        MarklineEngine.addOnParseErrorListener(listener)
        val activity = instrumentation.startActivitySync(Intent(instrumentation.targetContext, MarklineStreamActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        try {
            val stream = activity.javaClass.getDeclaredField("stream").apply { isAccessible = true }.get(activity) as com.tsuijunxi.markline.api.MarklineStream
            val chunks = activity.javaClass.getDeclaredField("chunks").apply { isAccessible = true }.get(activity) as List<*>
            for (index in 0..chunks.size) {
                val done = java.util.concurrent.CountDownLatch(1)
                var result: com.tsuijunxi.markline.api.MarklineStreamUpdate? = null
                val completion: (com.tsuijunxi.markline.api.MarklineStreamUpdate) -> Unit = { result = it; done.countDown() }
                if (index < chunks.size) stream.appendChunk(chunks[index] as String, completion) else stream.finish(completion)
                assertTrue("Chunk ${index + 1} timed out", done.await(10, java.util.concurrent.TimeUnit.SECONDS))
                val update = requireNotNull(result)
                try {
                    assertTrue("Chunk ${index + 1}: ${update.status}, fallback=${update.profile?.fallbackReason}, errors=$errors", update.published)
                    assertEquals(index == chunks.size, update.final)
                } finally { update.document?.close() }
            }
        } finally {
            MarklineEngine.removeOnParseErrorListener(listener)
            instrumentation.runOnMainSync { activity.finish() }
        }
    }
    @Test fun streamingDemoLoadsSharedIOSFixture() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        MarklineInitializer.init(instrumentation.targetContext.applicationContext as Application)
        val activity = instrumentation.startActivitySync(Intent(instrumentation.targetContext, MarklineStreamActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        try {
            val fixture = activity.assets.open("markline_streaming.md").bufferedReader(Charsets.UTF_8).use { it.readText() }
            instrumentation.runOnMainSync {
                val chunks = activity.javaClass.getDeclaredField("chunks").apply { isAccessible = true }.get(activity) as List<*>
                assertEquals(fixture, chunks.joinToString(""))
                assertEquals(10, chunks.size)
                assertTrue(fixture.contains("## 五、持续增长的正文"))
                assertTrue(fixture.contains("width=\"240\" height=\"160\""))
                val playback = activity.javaClass.getDeclaredField("marklineView").apply { isAccessible = true }.get(activity) as MarklinePlaybackView
                val document = MarklineView::class.java.getDeclaredField("document").apply { isAccessible = true }.get(playback.contentView) as MarklineDocument
                assertFalse("The shared Chinese demo must use LTR container defaults, matching iOS", document.param.enableSemanticContentRightToLeft)
            }
        } finally {
            instrumentation.runOnMainSync { activity.finish() }
        }
    }
    @Test fun playbackReachesTheFinalParagraphWithoutShowAll() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        MarklineInitializer.init(instrumentation.targetContext.applicationContext as Application)
        val activity = instrumentation.startActivitySync(Intent(instrumentation.targetContext, MarklineStreamActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        fun descendants(view: View): List<View> = listOf(view) + if (view is ViewGroup) (0 until view.childCount).flatMap { descendants(view.getChildAt(it)) } else emptyList()
        try {
            instrumentation.runOnMainSync {
                val views = descendants(activity.window.decorView)
                views.filterIsInstance<android.widget.Spinner>().single().setSelection(2)
                views.filterIsInstance<Button>().single { it.text == "开始" }.performClick()
            }
            var complete = false
            val deadline = System.nanoTime() + 45_000_000_000L
            while (!complete && System.nanoTime() < deadline) {
                instrumentation.runOnMainSync {
                    val views = descendants(activity.window.decorView)
                    complete = views.filterIsInstance<TextView>().any { it.text.contains("接收完成 10/10 · 播放完成") }
                }
                if (!complete) Thread.sleep(100)
            }
            assertTrue("Playback must drain the latest pending document and finish", complete)
            instrumentation.runOnMainSync {
                val playback = descendants(activity.window.decorView).filterIsInstance<MarklinePlaybackView>().single()
                assertTrue(playback.isPlaybackComplete)
                val field = MarklineView::class.java.getDeclaredField("document").apply { isAccessible = true }
                val document = field.get(playback.contentView) as MarklineDocument
                assertTrue(document.findText("五、持续增长的正文").isNotEmpty())
                assertTrue(document.findText("旧内容覆盖新内容").isNotEmpty())
            }
        } finally {
            instrumentation.runOnMainSync { activity.finish() }
        }
    }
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
            assertEquals(listOf("Markline 扩展语法", "Markline 生产样例集", "Markline 流式渲染", "Markline QA 聊天", "大消息测试"), titles)
            assertEquals(listOf("markline_extended_grammar.plist", "markline_production_gallery.plist"), activity.assets.list("plists")!!.sorted())
        } finally {
            instrumentation.runOnMainSync { activity.finish() }
        }
    }
    @Test fun largeMessageEntryBuildsTheWholeGalleryInOneDocument() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext
        val monitor = instrumentation.addMonitor(MarklineListActivity::class.java.name, null, false)
        val menu = instrumentation.startActivitySync(Intent(context, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MainActivity
        var activity: MarklineListActivity? = null
        try {
            instrumentation.runOnMainSync {
                val entries = menu.findViewById<ViewGroup>(R.id.linearLayout)
                val entry = (0 until entries.childCount).map { entries.getChildAt(it) as TextView }.single { it.text == "大消息测试" }
                assertTrue(entry.performClick())
            }
            activity = instrumentation.waitForMonitorWithTimeout(monitor, 5000) as? MarklineListActivity
            assertNotNull("Large message entry should open the sample viewer", activity)
            val viewer = requireNotNull(activity)
            lateinit var viewModel: MarklineListViewModel
            instrumentation.runOnMainSync { viewModel = androidx.lifecycle.ViewModelProvider(viewer)[MarklineListViewModel::class.java] }
            var documents: List<MarklineDocument>? = null
            val deadline = System.nanoTime() + 20_000_000_000L
            while (documents == null && System.nanoTime() < deadline) {
                instrumentation.runOnMainSync { documents = viewModel.documentListLiveData.value }
                if (documents == null) Thread.sleep(20)
            }
            val samples = context.assets.open("plists/markline_production_gallery.plist").use {
                (PropertyListParser.parse(it) as NSArray).array.map { item -> item.toJavaObject(String::class.java) }
            }
            assertTrue(samples.size > 20)
            assertEquals(1, documents?.size)
            val document = requireNotNull(documents).single()
            assertEquals(samples.joinToString("\n\n"), document.param.content)
            assertTrue(document.getHeight() > 3000)
            assertTrue(document.findText("Markline Production Gallery").isNotEmpty())
            assertTrue(document.findText("图片嵌套：表格大图").isNotEmpty())
            var laidOut = false
            val layoutDeadline = System.nanoTime() + 5_000_000_000L
            while (!laidOut && System.nanoTime() < layoutDeadline) {
                instrumentation.runOnMainSync {
                    val list = viewer.findViewById<androidx.recyclerview.widget.RecyclerView>(R.id.recycler_view)
                    val body = list.findViewHolderForAdapterPosition(0)?.itemView?.findViewById<MarklineView>(R.id.markline_view)
                    laidOut = body != null && body.width > 0 && body.height > 0
                }
                if (!laidOut) Thread.sleep(20)
            }
            assertTrue("Large message should be laid out within five seconds", laidOut)
            instrumentation.runOnMainSync {
                val list = viewer.findViewById<androidx.recyclerview.widget.RecyclerView>(R.id.recycler_view)
                val holder = list.findViewHolderForAdapterPosition(0)
                assertNotNull(holder)
                val body = requireNotNull(holder).itemView.findViewById<MarklineView>(R.id.markline_view)
                fun call(name: String, x: Float, y: Float) = MarklineView::class.java
                    .getDeclaredMethod(name, Float::class.javaPrimitiveType, Float::class.javaPrimitiveType)
                    .apply { isAccessible = true }.invoke(body, x, y)
                fun field(name: String): Any? = MarklineView::class.java.getDeclaredField(name).apply { isAccessible = true }.get(body)
                val visible = android.graphics.Rect()
                assertTrue(body.getLocalVisibleRect(visible))
                call("beginSelectionAtViewPoint", 4 * screenDensity, visible.top + 8 * screenDensity)
                assertTrue(body.selectedText.isNotEmpty())
                val initialLength = body.selectedText.length
                call("updateSelectionAutoScroll", body.width * 0.5f, visible.bottom - screenDensity)
                assertTrue((field("autoScrollVerticalPixelsPerFrame") as Int) > 0)
                val frame = field("selectionAutoScroll") as Runnable
                val before = list.computeVerticalScrollOffset()
                repeat(30) { frame.run() }
                assertTrue(list.computeVerticalScrollOffset() > before)
                assertTrue(body.selectedText.length > initialLength)
                val afterDown = list.computeVerticalScrollOffset()
                assertTrue(body.getLocalVisibleRect(visible))
                call("updateSelectionAutoScroll", body.width * 0.5f, visible.top + screenDensity)
                assertTrue((field("autoScrollVerticalPixelsPerFrame") as Int) < 0)
                repeat(10) { frame.run() }
                assertTrue(list.computeVerticalScrollOffset() < afterDown)
                val up = android.view.MotionEvent.obtain(0, 0, android.view.MotionEvent.ACTION_UP, body.width * 0.5f, visible.top + screenDensity, 0)
                body.onTouchEvent(up)
                up.recycle()
                assertEquals(0, field("autoScrollVerticalPixelsPerFrame"))
                val stopped = list.computeVerticalScrollOffset()
                frame.run()
                assertEquals(stopped, list.computeVerticalScrollOffset())
                body.cancelSelection()
                assertEquals("", body.selectedText)
            }
        } finally {
            instrumentation.removeMonitor(monitor)
            instrumentation.runOnMainSync { activity?.finish(); menu.finish() }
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
