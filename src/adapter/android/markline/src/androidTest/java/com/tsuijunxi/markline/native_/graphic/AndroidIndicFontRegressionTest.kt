//
//  AndroidIndicFontRegressionTest.kt
//  Markline
//
//  Created by tsuijunxi on 12/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.os.Build
import android.util.Log
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineParam
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assert.assertSame
import org.junit.Assume.assumeTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File

@RunWith(AndroidJUnit4::class)
class AndroidIndicFontRegressionTest {
    @Test fun registeredSystemFaceKeepsVersionIdentityAndSharesTheDrawingFont() {
        assumeTrue(Build.VERSION.SDK_INT >= 31)
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(context)
        val path = "/system/fonts/Roboto-Regular.ttf"
        assumeTrue(File(path).canRead())
        val registered = RegisteredSystemFonts.find(path, 0, 400, false)
        assumeTrue(registered != null)
        val source = "system-font/Roboto-Regular.ttf"
        assertTrue(AndroidFontCatalogHost.register(listOf(AndroidFontFaceManifest("SystemFontReuseProbe", source))))
        val generation = AndroidFontCatalogHost.generation()
        val id = requireNotNull(AndroidFontCatalogHost.stableFontId(source))
        assertTrue(id.startsWith("android-system-v1:"))
        val resolver = AndroidFontCatalogHost.fontResolver()
        assertSame(registered, resolver.resolve(id, generation))
        assertSame(registered, resolver.resolve(id, generation))
        val glyph = AndroidFontCatalogHost.shapeFirstGlyph(source, "A")
        assertTrue(glyph > 0)
        val bitmap = Bitmap.createBitmap(96, 96, Bitmap.Config.ARGB_8888)
        val graphics = Graphics2D(context, Canvas(bitmap))
        try {
            instrumentation.runOnMainSync {
                assertEquals(Graphics2D.TEXT_TRANSACTION_READY, graphics.beginTextRenderTransaction())
                assertEquals(AndroidRetainedGlyphCanvasBackend.DRAWN,
                    graphics.drawRetainedGlyphs(intArrayOf(glyph), floatArrayOf(16f, 64f), id, generation, 32f))
                assertEquals(Graphics2D.TEXT_TRANSACTION_COMMITTED, graphics.commitTextRenderTransaction())
            }
            assertTrue((0 until 96).any { y -> (0 until 96).any { x -> bitmap.getPixel(x, y) ushr 24 != 0 } })
        } finally { graphics.releaseCommittedTextBitmap(); bitmap.recycle() }
    }

    @Test fun punctuationAfterEmojiUsesTextSpacing() {
        val context = InstrumentationRegistry.getInstrumentation().targetContext.applicationContext as Application
        MarklineEngine.init(context)
        fun separatorWidth(prefix: String): Float {
            val param = MarklineParam("$prefix, flags", MLSize(500f, TypedValue.COMPLEX_UNIT_DIP),
                MLSize(24f, TypedValue.COMPLEX_UNIT_DIP), fontName = "sans")
            return requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
                val match = document.findText(", ").single()
                assertEquals("Separator must have continuous selection geometry", 1, match.fragments.size)
                match.fragments.single().width
            }
        }
        val expected = separatorWidth("A")
        assertTrue(expected > 0f)
        for (emoji in listOf("😀", "👨‍👩‍👧‍👦", "👍🏽", "1️⃣")) {
            val actual = separatorWidth(emoji)
            Log.i("MarklineIndic", "separator=$emoji expected=$expected actual=$actual")
            assertEquals("Comma and space after $emoji must use text font metrics", expected, actual, 0.1f)
        }
    }

    @Test fun systemIndicFacesAndKeycapsRenderThroughSdk() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(context)
        val rows = listOf(
            "Devanagari" to "हिन्दी मराठी", "Bengali" to "বাংলা",
            "Tamil" to "தமிழ்", "Telugu" to "తెలుగు",
            "Malayalam" to "മലയാളം", "Thai" to "ภาษาไทย")
        for ((script, text) in rows) {
            val font = listOf("NotoSans$script-Regular.ttf", "NotoSans$script-VF.ttf",
                "NotoSans${script}UI-Regular.ttf", "NotoSans${script}UI-VF.ttf")
                .map { File("/system/fonts", it) }.firstOrNull { it.canRead() } ?: continue
            val source = "system-font/${font.name}"
            assertTrue("Available $script face must be installed in native catalog",
                !AndroidFontCatalogHost.stableFontId(source).isNullOrEmpty())
            assertTrue("$script must produce a real glyph", AndroidFontCatalogHost.shapeFirstGlyph(source, text) > 0)
        }
        val bitmap = Bitmap.createBitmap(1000, 960, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap).apply { drawColor(Color.WHITE) }
        val graphics = Graphics2D(context, canvas)
        try {
            val samples = rows.map { "${it.first}: ${it.second}" } +
                listOf("Keycaps: 1️⃣ 2️⃣ #️⃣ *️⃣", "Emoji: 👨‍👩‍👧‍👦, flags 🇨🇳 🇺🇸, skin 👍🏽, text")
            for ((index, text) in samples.withIndex()) {
                val param = MarklineParam(text, MLSize(1000f, TypedValue.COMPLEX_UNIT_PX),
                    MLSize(44f, TypedValue.COMPLEX_UNIT_PX), fontName = "sans")
                requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
                    instrumentation.runOnMainSync {
                        canvas.save()
                        try {
                            canvas.translate(0f, 10f + index * 110f)
                            canvas.clipRect(0, 0, 1000, 100)
                            canvas.scale(com.tsuijunxi.markline.native_.utils.screenDensity,
                                com.tsuijunxi.markline.native_.utils.screenDensity)
                            assertTrue("SDK must publish $text", document.paintFullPlan(graphics, 0, 0))
                        } finally { canvas.restore() }
                    }
                }
            }
            val output = File(context.getExternalFilesDir(null), "indic-keycap-regression.png")
            output.outputStream().use { bitmap.compress(Bitmap.CompressFormat.PNG, 100, it) }
            Log.i("MarklineIndic", "artifact=${output.absolutePath}")
        } finally {
            graphics.releaseCommittedTextBitmap()
            bitmap.recycle()
        }
    }
}
