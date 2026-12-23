//
//  MarklineChatDemoTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.content.Intent
import android.view.View
import android.widget.Button
import androidx.recyclerview.widget.RecyclerView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklinePlaybackView
import org.json.JSONObject
import org.json.JSONArray
import java.io.File
import android.graphics.Bitmap
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class MarklineChatDemoTest {
    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private fun main(block: () -> Unit) {
        var failure: Throwable? = null
        instrumentation.runOnMainSync { try { block() } catch (error: Throwable) { failure = error } }
        failure?.let { throw it }
    }
    private fun field(target: Any, name: String): Any? = target.javaClass.getDeclaredField(name).apply { isAccessible = true }.get(target)
    private fun messages(activity: MarklineChatActivity) = field(activity, "messages") as List<*>
    private fun waitFor(message: String, condition: () -> Boolean) {
        val deadline = System.nanoTime()+20_000_000_000L
        while (System.nanoTime() < deadline) {
            var result = false; main { result = condition() }
            if (result) return
            Thread.sleep(25)
        }
        fail(message)
    }
    private fun withDemo(block: (MarklineChatActivity, View) -> Unit) {
        val context = instrumentation.targetContext
        val activity = instrumentation.startActivitySync(Intent(context, MarklineChatActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as MarklineChatActivity
        try {
            waitFor("History did not build") { messages(activity).size == 4 && messages(activity).filterNotNull().filter { field(it, "assistant") == true }.all { field(it, "document") != null } }
            // Lifecycle checks use the text/code fixtures; remote image loading is exercised in the image integration suite.
            main { activity.javaClass.getDeclaredField("sampleIndex").apply { isAccessible = true }.setInt(activity, 0) }
            block(activity, activity.window.decorView)
        } finally { main { activity.finish() } }
    }
    @Test fun systemThemeSwitchPreservesMessagesAndContinuesTheActiveAnswer() = withDemo { activity, root ->
        fun shell(command: String): String = android.os.ParcelFileDescriptor.AutoCloseInputStream(
            instrumentation.uiAutomation.executeShellCommand(command)).bufferedReader().use { it.readText() }
        val initiallyDark = shell("cmd uimode night").contains("yes")
        main {
            activity.javaClass.getDeclaredField("sampleIndex").apply { isAccessible = true }.setInt(activity, 3)
            root.findViewWithTag<Button>("chat-发送").performClick()
        }
        waitFor("Long answer did not start") { (field(messages(activity).last()!!, "source") as String).length > 60 }
        var messageId: Any? = null
        main { messageId = field(messages(activity).last()!!, "id") }
        try {
            for (dark in listOf(!initiallyDark, initiallyDark)) {
                var prefix = ""
                main { prefix = field(messages(activity).last()!!, "source") as String }
                shell("cmd uimode night " + if (dark) "yes" else "no")
                val expected = if (dark) 0xffe6edf3.toInt() else 0xff111827.toInt()
                waitFor("Theme did not reach all document publications") {
                    messages(activity).filterNotNull().filter { field(it, "assistant") == true }.all {
                        (field(it, "document") as? MarklineDocument)?.param?.foregroundColor == expected
                    }
                }
                waitFor("Streaming did not continue after theme switch") {
                    (field(messages(activity).last()!!, "source") as String).length > prefix.length
                }
                main {
                    assertEquals(6, messages(activity).size)
                    val answer = messages(activity).last()!!
                    assertEquals(messageId, field(answer, "id"))
                    assertTrue((field(answer, "source") as String).startsWith(prefix))
                    assertEquals(expected, root.findViewWithTag<android.widget.EditText>("chat-input").currentTextColor)
                }
            }
            main { root.findViewWithTag<Button>("chat-停止").performClick() }
            waitFor("Stop after switching themes did not finish") { field(activity, "active") == null }
        } finally { shell("cmd uimode night " + if (initiallyDark) "yes" else "no") }
    }

    @Test fun stoppedAnswerMatchesFullBuildAndSurvivesRowRecycling() = withDemo { activity, root ->
        main { root.findViewWithTag<Button>("chat-发送").performClick() }
        waitFor("Stream did not append input") { (field(messages(activity).last()!!, "source") as String).length > 80 }
        main { root.findViewWithTag<Button>("chat-停止").performClick() }
        waitFor("Stop did not finalize publication") { field(activity, "active") == null }
        lateinit var source: String
        lateinit var document: MarklineDocument
        var id: Any? = null
        main {
            val last = messages(activity).last()!!
            source = field(last, "source") as String; document = field(last, "document") as MarklineDocument
            id = field(last, "id")
        }
        val full = MarklineEngine.buildDocument(document.param.withContent(source))!!
        try { assertEquals(full.getRawContent(), document.getRawContent()); assertEquals(full.getHeight(), document.getHeight()) }
        finally { full.close() }
        main { root.findViewWithTag<RecyclerView>("chat-list").scrollToPosition(0) }
        instrumentation.waitForIdleSync()
        main { root.findViewWithTag<RecyclerView>("chat-list").scrollToPosition(messages(activity).lastIndex) }
        instrumentation.waitForIdleSync()
        main { assertTrue(document.getHeight() > 0); root.findViewWithTag<Button>("chat-重试").performClick() }
        waitFor("Retry did not restart") { (field(messages(activity).last()!!, "source") as String).isNotEmpty() }
        main { assertEquals(6, messages(activity).size); assertEquals(id, field(messages(activity).last()!!, "id")); root.findViewWithTag<Button>("chat-停止").performClick() }
        waitFor("Retry stop did not finish") { field(activity, "active") == null }
    }
    @Test fun resetRejectsLateResultsAndRapidQuestionsKeepTheirIdentity() = withDemo { activity, root ->
        main {
            root.findViewWithTag<Button>("chat-发送").performClick()
            root.findViewWithTag<Button>("chat-发送").performClick()
        }
        waitFor("Two questions were not inserted") { messages(activity).size == 8 }
        main { assertNotEquals(field(messages(activity)[5]!!, "id"), field(messages(activity)[7]!!, "id")) }
        main {
            val reset = android.widget.PopupMenu(activity, root).menu.add(0, 2, 0, "重置")
            activity.onOptionsItemSelected(reset)
        }
        waitFor("Reset did not restore seed history") { messages(activity).size == 4 && field(activity, "active") == null && messages(activity).filterNotNull().filter { field(it, "assistant") == true }.all { field(it, "document") != null } }
        Thread.sleep(500)
        main { assertEquals(4, messages(activity).size); assertNull(field(activity, "active")) }
    }
    private fun playback(message: Any) = field(message, "playback") as? MarklinePlaybackView
    private fun playbackFinished(message: Any) = field(message, "inputFinished") == true && playback(message)?.isPlaybackComplete != false
    private fun wholeAnswerChunks(activity: MarklineChatActivity, interval: Long) {
        (field(activity, "fixture") as JSONObject).put("chunkSizes", JSONArray().put(10000)).put("intervalMillis", interval)
    }
    private fun screenshot(name: String) {
        val bitmap = instrumentation.uiAutomation.takeScreenshot() ?: return
        val folder = File(instrumentation.targetContext.getExternalFilesDir(null), "qa-playback").apply { mkdirs() }
        File(folder, "$name.png").outputStream().use { bitmap.compress(Bitmap.CompressFormat.PNG, 100, it) }
        bitmap.recycle()
    }
    @Test fun continuousPlaybackKeepsScrollingWhileRowsRequestLayout() = withDemo { activity, root ->
        val list = root.findViewWithTag<RecyclerView>("chat-list")
        val manager = list.layoutManager as androidx.recyclerview.widget.LinearLayoutManager
        var scrolled = 0
        lateinit var clock: android.view.Choreographer
        val layoutPulse = object : android.view.Choreographer.FrameCallback {
            override fun doFrame(time: Long) {
                list.requestLayout()
                clock.postFrameCallback(this)
            }
        }
        main {
            (field(activity, "turns") as JSONArray).getJSONObject(0).put("answer",
                (1..100).joinToString("\n\n") { "第${it}行：持续输出新的文字，检查自动跟随是否仍然滚动。" })
            wholeAnswerChunks(activity, 1)
            root.findViewWithTag<Button>("chat-发送").performClick()
        }
        waitFor("Continuous answer did not start") { playback(messages(activity).last()!!)?.isPlaying == true }
        main {
            playback(messages(activity).last()!!)!!.playbackRate = 180.0
            clock = android.view.Choreographer.getInstance()
            activity.javaClass.getDeclaredMethod("stopFollowingClock").apply { isAccessible = true }.invoke(activity)
            // Model continuous publications requesting layout ahead of the follow callback.
            clock.postFrameCallback(layoutPulse)
            activity.javaClass.getDeclaredMethod("startFollowingClock").apply { isAccessible = true }.invoke(activity)
            list.addOnScrollListener(object : RecyclerView.OnScrollListener() {
                override fun onScrolled(view: RecyclerView, dx: Int, dy: Int) { scrolled += dy }
            })
        }
        try {
            waitFor("Growing playback did not scroll and keep the revealed tail visible") {
                val container = playback(messages(activity).last()!!)
                val tail = manager.findViewByPosition(messages(activity).lastIndex)
                container != null && container.isPlaying && field(activity, "following") == true &&
                    container.displayHeight * activity.resources.displayMetrics.density > list.height * 1.5 &&
                    scrolled > list.height / 2 && tail != null &&
                    manager.getDecoratedBottom(tail) - (list.height - list.paddingBottom) <= 96 * activity.resources.displayMetrics.density
            }
        } finally {
            main { clock.removeFrameCallback(layoutPulse); root.findViewWithTag<Button>("chat-停止").performClick() }
        }
    }

    @Test fun growingTailDoesNotMoveViewportBeforeTheFollowClockScrolls() = withDemo { activity, root ->
        val list = root.findViewWithTag<RecyclerView>("chat-list")
        val manager = list.layoutManager as androidx.recyclerview.widget.LinearLayoutManager
        instrumentation.waitForIdleSync()
        lateinit var tail: View
        var position = 0
        var top = 0
        var targetHeight = 0
        main {
            activity.javaClass.getDeclaredMethod("stopFollowingClock").apply { isAccessible = true }.invoke(activity)
            position = manager.findFirstVisibleItemPosition()
            top = manager.getDecoratedTop(requireNotNull(manager.findViewByPosition(position)))
            tail = requireNotNull(manager.findViewByPosition(messages(activity).lastIndex))
            targetHeight = tail.height + (80 * activity.resources.displayMetrics.density).toInt()
            tail.layoutParams = tail.layoutParams.apply { height = targetHeight }
        }
        waitFor("Tail did not grow") { tail.height == targetHeight }
        main {
            val anchor = requireNotNull(manager.findViewByPosition(position))
            assertEquals("Row growth must not jump the viewport before animated following", top, manager.getDecoratedTop(anchor))
        }
    }

    @Test fun completingVisibleImageAnswerKeepsTheLoadedViewAndRequest() = withDemo { activity, root ->
        val previous = MarklineEngine.getImageLoader()
        var requests = 0
        val bitmap = Bitmap.createBitmap(80, 40, Bitmap.Config.ARGB_8888).apply { eraseColor(android.graphics.Color.GREEN) }
        val loader = object : com.tsuijunxi.markline.api.IImageLoader {
            override fun load(imageview: android.widget.ImageView, url: String, callback: com.tsuijunxi.markline.api.IImageLoader.ILoadResult?) {
                requests++
                imageview.setImageBitmap(bitmap)
                callback?.onLoadSuccess(80, 40)
            }
        }
        try {
            main {
                MarklineEngine.registerImageLoader(loader)
                (field(activity, "turns") as JSONArray).getJSONObject(0).put("answer",
                    "<img src=\"https://example.com/qa-stable-image.png\" width=\"160\" height=\"80\" />\n\n" + "播放完成后图片保持不变。".repeat(8))
                wholeAnswerChunks(activity, 1)
                root.findViewWithTag<Button>("chat-发送").performClick()
            }
            lateinit var answer: Any
            lateinit var container: MarklinePlaybackView
            lateinit var image: android.widget.ImageView
            waitFor("Image answer did not load during playback") {
                val current = messages(activity).last()!!
                playback(current)?.let { it.isPlaying && it.findViewById<android.widget.ImageView>(com.tsuijunxi.markline.R.id.markline_image_iv)?.drawable != null } == true
            }
            main {
                answer = messages(activity).last()!!; container = playback(answer)!!
                image = container.findViewById(com.tsuijunxi.markline.R.id.markline_image_iv)
                container.playbackRate = 1000.0
            }
            waitFor("Image answer did not finish") { playbackFinished(answer) && field(answer, "status") == "已完成" }
            main {
                assertSame("Finishing must not replace the visible playback host", container, playback(answer))
                assertTrue(container.isAttachedToWindow)
                assertSame(image, container.findViewById(com.tsuijunxi.markline.R.id.markline_image_iv))
                assertNotNull(image.drawable)
                assertEquals("An unchanged image must load only once", 1, requests)
                activity.javaClass.getDeclaredField("following").apply { isAccessible = true }.setBoolean(activity, false)
                root.findViewWithTag<RecyclerView>("chat-list").scrollToPosition(0)
            }
            waitFor("Completed offscreen row retained its playback container") { playback(answer) == null }
            main { assertNull("Recycling must release the completed image", image.drawable) }
        } finally {
            main {
                activity.finish()
                if (previous != null) MarklineEngine.registerImageLoader(previous)
            }
        }
    }

    @Test fun onePublishedDocumentRevealsProgressivelyBetweenInputBatches() = withDemo { activity, root ->
        main {
            wholeAnswerChunks(activity, 2500)
            root.findViewWithTag<Button>("chat-发送").performClick()
            // Drive exactly one input tick. A delayed finish is a legitimate new
            // publication and must not race this within-publication assertion.
            val handler = field(activity, "main") as android.os.Handler
            val inputTick = field(activity, "tick") as Runnable
            handler.removeCallbacks(inputTick)
            inputTick.run()
            handler.removeCallbacks(inputTick)
        }
        waitFor("Published answer did not start progressive playback") {
            val answer = messages(activity).last()!!
            field(answer, "document") != null && playback(answer)?.isPlaying == true && !playback(answer)?.contentDescription.isNullOrEmpty()
        }
        lateinit var document: Any
        lateinit var container: MarklinePlaybackView
        lateinit var before: String
        main {
            val answer = messages(activity).last()!!
            document = field(answer, "document")!!; container = playback(answer)!!
            assertEquals(60.0, container.playbackRate, 0.0)
            before = container.contentDescription.toString()
        }
        screenshot("within-publication-early")
        Thread.sleep(180)
        main {
            val answer = messages(activity).last()!!
            assertSame("Playback must not rebuild/rebind the document for every character", document, field(answer, "document"))
            assertSame(container, playback(answer))
            val after = container.contentDescription.toString()
            assertTrue("Text did not advance between input batches", after.length > before.length)
            assertTrue("Previously revealed text changed", after.startsWith(before))
        }
        screenshot("within-publication-later")
        main { root.findViewWithTag<Button>("chat-停止").performClick() }
        waitFor("Stop did not finish playback and the source") { field(activity, "active") == null && playbackFinished(messages(activity).last()!!) }
    }
    @Test fun rowRecyclingKeepsPlaybackIdentityAndResumesWithoutReplayingThePrefix() = withDemo { activity, root ->
        main { wholeAnswerChunks(activity, 1); root.findViewWithTag<Button>("chat-发送").performClick() }
        waitFor("Final answer did not begin onscreen playback") {
            val answer = messages(activity).last()!!
            field(answer, "inputFinished") == true && playback(answer)?.let {
                it.isPlaying && it.isAttachedToWindow && !it.contentDescription.isNullOrEmpty()
            } == true
        }
        lateinit var answer: Any
        lateinit var container: MarklinePlaybackView
        val list = root.findViewWithTag<RecyclerView>("chat-list")
        main {
            answer = messages(activity).last()!!; container = playback(answer)!!
            // Model the reader leaving the tail before programmatically recycling the row.
            activity.javaClass.getDeclaredField("following").apply { isAccessible = true }.setBoolean(activity, false)
            list.scrollToPosition(0)
        }
        waitFor("Playback row did not leave the window") {
            container.parent == null && !container.isAttachedToWindow && (list.layoutManager as androidx.recyclerview.widget.LinearLayoutManager).findFirstVisibleItemPosition() == 0
        }
        lateinit var pausedText: String
        main { pausedText = container.contentDescription.toString(); assertSame(container, playback(answer)) }
        Thread.sleep(200)
        main {
            assertSame(container, playback(answer))
            assertNull("Reading history must not reattach the tail", container.parent)
            assertEquals("Offscreen playback must pause", pausedText, container.contentDescription.toString())
            list.scrollToPosition(messages(activity).lastIndex)
        }
        waitFor("Reattached row did not resume the same playback") {
            playback(answer) === container && container.isAttachedToWindow && container.contentDescription.toString().length > pausedText.length
        }
        main { assertTrue(container.contentDescription.toString().startsWith(pausedText)) }
        waitFor("Playback did not naturally finish") { playbackFinished(answer) && field(answer, "status") == "已完成" }
    }
    @Test fun stopRemainsAvailableAfterInputFinishesWhileTextIsStillPlaying() = withDemo { activity, root ->
        main { wholeAnswerChunks(activity, 1); root.findViewWithTag<Button>("chat-发送").performClick() }
        waitFor("Input did not finish ahead of playback") {
            val answer = messages(activity).last()!!
            field(activity, "active") == null && field(answer, "inputFinished") == true && playback(answer)?.isPlaying == true
        }
        main {
            val stop = root.findViewWithTag<Button>("chat-停止")
            assertTrue("Stop must remain enabled while revealing buffered text", stop.isEnabled)
            stop.performClick()
        }
        waitFor("Stop did not reveal the final document") { playbackFinished(messages(activity).last()!!) }
        lateinit var source: String
        lateinit var document: MarklineDocument
        main {
            val answer = messages(activity).last()!!
            assertEquals("已停止", field(answer, "status"))
            source = field(answer, "source") as String
            document = field(answer, "document") as MarklineDocument
        }
        val full = MarklineEngine.buildDocument(document.param.withContent(source))!!
        try { assertEquals(full.getRawContent(), document.getRawContent()); assertEquals(full.getHeight(), document.getHeight()) }
        finally { full.close() }
    }
    @Test fun automaticConversationWaitsForPlaybackBeforeSendingTheNextQuestion() = withDemo { activity, root ->
        main {
            wholeAnswerChunks(activity, 1)
            val auto = android.widget.PopupMenu(activity, root).menu.add(0, 1, 0, "连问5轮")
            activity.onOptionsItemSelected(auto)
        }
        waitFor("First automatic answer did not finish input") {
            messages(activity).size == 6 && field(activity, "active") == null && playback(messages(activity).last()!!)?.isPlaying == true
        }
        Thread.sleep(400)
        main { assertEquals("Next question was sent before the previous answer finished playing", 6, messages(activity).size) }
        waitFor("Automatic conversation did not resume after playback") { messages(activity).size == 8 }
        main { root.findViewWithTag<Button>("chat-停止").performClick() }
        waitFor("Automatic conversation did not stop") { field(activity, "active") == null }
    }

    @Test fun defaultChunksKeepRevealedTextStableAcrossPublications() = withDemo { activity, root ->
        main { root.findViewWithTag<Button>("chat-发送").performClick() }
        waitFor("Default stream did not begin playback") { playback(messages(activity).last()!!)?.isPlaying == true }
        val publications = mutableSetOf<Int>()
        val samples = JSONArray()
        val started = android.os.SystemClock.elapsedRealtime()
        var revealed = ""
        var complete = false
        while (!complete && android.os.SystemClock.elapsedRealtime() - started < 20000) {
            main {
                val answer = messages(activity).last()!!
                field(answer, "document")?.let { publications.add(System.identityHashCode(it)) }
                val container = playback(answer)
                val text = container?.contentDescription?.toString()
                if (!text.isNullOrEmpty()) {
                    assertTrue("A newer publication replayed or replaced already revealed text", text.startsWith(revealed))
                    revealed = text
                }
                samples.put(JSONObject().put("atMs", android.os.SystemClock.elapsedRealtime()-started)
                    .put("sourceLength", (field(answer, "source") as String).length)
                    .put("revealedLength", revealed.length).put("displayHeight", container?.displayHeight)
                    .put("inputFinished", field(answer, "inputFinished")))
                complete = playbackFinished(answer) && field(answer, "status") == "已完成"
            }
            if (!complete) Thread.sleep(25)
        }
        val folder = File(instrumentation.targetContext.getExternalFilesDir(null), "qa-playback").apply { mkdirs() }
        File(folder, "default-chunks.json").writeText(samples.toString(2))
        assertTrue("Default stream playback did not finish", complete)
        assertTrue("Test did not exercise multiple native publications", publications.size >= 3)
        assertTrue("No progressive text was observed", revealed.length > 40)
        main { assertEquals("已完成", field(messages(activity).last()!!, "status")) }
    }

    @Test fun playbackUsesElapsedTimeAtBoth60And120Hz() = withDemo { activity, _ ->
        lateinit var parameters: com.tsuijunxi.markline.api.MarklineParam
        main { parameters = (field(messages(activity)[1]!!, "document") as MarklineDocument).param }
        val document = MarklineEngine.buildDocument(parameters.withContent("abcdefghijklmnopqrstuvwxy中文测试 ".repeat(24)))!!
        try {
            main {
                val advance = MarklinePlaybackView::class.java.declaredMethods.single {
                    it.name.startsWith("advancePlayback") && it.parameterTypes.contentEquals(arrayOf(java.lang.Double.TYPE))
                }.apply { isAccessible = true }
                for (rate in listOf(60.0, 100.0)) {
                    val progress = mutableListOf<Double>()
                    for (refreshRate in listOf(60, 120)) {
                        val view = MarklinePlaybackView(activity).apply { playbackEnabled = true; playbackRate = rate }
                        try {
                            assertTrue(view.adoptDocument(document.retain()))
                            // Unattached views have no live clock; drive exactly one second of frame intervals.
                            repeat(refreshRate) { advance.invoke(view, 1.0 / refreshRate) }
                            val actual = field(field(view, "frame")!!, "progress") as Double
                            assertEquals("Playback speed changed at $refreshRate Hz", rate, actual, 0.000001)
                            progress.add(actual)
                        } finally { view.release() }
                    }
                    assertEquals(progress[0], progress[1], 0.000001)
                }
            }
        } finally { document.close() }
    }

}
