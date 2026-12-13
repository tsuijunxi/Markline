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
}
