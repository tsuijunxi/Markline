//
//  MarklineDefaultEmojiRegressionTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.util.TypedValue
import android.view.View
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.*
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.util.concurrent.CopyOnWriteArrayList
import kotlin.math.ceil

@RunWith(AndroidJUnit4::class)
class MarklineDefaultEmojiRegressionTest {
    private val instrumentation get() = InstrumentationRegistry.getInstrumentation()

    private fun withDocument(source: String, inspect: (MarklineDocument) -> Unit) {
        MarklineEngine.init(instrumentation.targetContext.applicationContext as Application)
        val errors = CopyOnWriteArrayList<String>()
        val listener = object : OnParseErrorListener {
            override fun onParseError(parseContent: String, errorMsg: String) { errors.add(errorMsg) }
        }
        MarklineEngine.addOnParseErrorListener(listener)
        try {
            val document = MarklineEngine.buildDocument(MarklineParam(source,
                MLSize(360f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))
            instrumentation.waitForIdleSync()
            assertTrue(errors.joinToString("\n"), errors.isEmpty())
            assertNotNull("Default catalog must build this document", document)
            requireNotNull(document).use(inspect)
        } finally {
            MarklineEngine.removeOnParseErrorListener(listener)
        }
    }

    @Test fun flagsAndOriginalCorpusBuildWithDefaultFonts() {
        withDocument("\uD83C\uDDE8\uD83C\uDDF3 \uD83C\uDDEF\uD83C\uDDF5 \uD83C\uDDF0\uD83C\uDDF7 \uD83C\uDDFA\uD83C\uDDF3") {
            assertEquals("\uD83C\uDDE8\uD83C\uDDF3", it.findText("\uD83C\uDDE8\uD83C\uDDF3").first().selectedText)
        }
        val source = instrumentation.context.assets.open("03-graphemes.md").use {
            String(it.readBytes(), Charsets.UTF_8)
        }
        withDocument(source) { document ->
            listOf("START_03", "MIDDLE_03", "END_03").forEach {
                assertTrue(document.getRawContent().orEmpty().contains(it))
            }
            assertEquals("\uD83C\uDDE8\uD83C\uDDF3", document.findText("\uD83C\uDDE8\uD83C\uDDF3").first().selectedText)
        }
    }

    @Test fun missingScalarKeepsOriginalTextAndPaintsVisibleNotdef() {
        val missing = String(Character.toChars(0x10fffd))
        withDocument("before\n\n$missing\n\nafter") { document ->
            assertTrue(document.getRawContent().orEmpty().contains(missing))
            val match = document.findText(missing).single()
            assertEquals(missing, match.selectedText)
            assertEquals(4, match.sourceEnd - match.sourceStart)
            val rect = match.fragments.single()
            assertTrue(rect.width > 0f && rect.height > 0f)
            var failure: Throwable? = null
            instrumentation.runOnMainSync {
                try {
                    val context = instrumentation.targetContext
                    val density = context.resources.displayMetrics.density
                    val width = ceil(document.getWidth() * density).toInt().coerceAtLeast(1)
                    val height = ceil(document.getHeight() * density).toInt().coerceAtLeast(1)
                    val bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888)
                    val view = MarklineView(context)
                    try {
                        view.adoptDocument(document.retain())
                        view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                            View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
                        view.layout(0, 0, width, height)
                        bitmap.eraseColor(Color.WHITE)
                        view.draw(Canvas(bitmap))
                        val left = (rect.x * density).toInt().coerceIn(0, width - 1)
                        val top = (rect.y * density).toInt().coerceIn(0, height - 1)
                        val right = ceil((rect.x + rect.width) * density).toInt().coerceIn(left + 1, width)
                        val bottom = ceil((rect.y + rect.height) * density).toInt().coerceIn(top + 1, height)
                        var ink = 0
                        for (y in top until bottom) for (x in left until right) {
                            if (bitmap.getPixel(x, y) != Color.WHITE) ink++
                        }
                        assertTrue("Missing-character box must paint visible pixels", ink > 0)
                    } finally {
                        view.release()
                        bitmap.recycle()
                    }
                } catch (error: Throwable) { failure = error }
            }
            failure?.let { throw it }
        }
    }

    @Test fun newerEmojiOnOlderFontsDoesNotRejectSurroundingText() {
        val newer = String(Character.toChars(0x1fae8))
        withDocument("prefix $newer suffix") {
            assertTrue(it.getRawContent().orEmpty().contains("prefix"))
            assertTrue(it.getRawContent().orEmpty().contains("suffix"))
            assertEquals(newer, it.findText(newer).single().selectedText)
        }
    }
}
