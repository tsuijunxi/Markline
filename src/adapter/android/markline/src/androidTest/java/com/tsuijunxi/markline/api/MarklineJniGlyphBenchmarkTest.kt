//
//  MarklineJniGlyphBenchmarkTest.kt
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//  JNI transfer, real GPU pixel and redraw allocation regression.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.HardwareRenderer
import android.graphics.PixelFormat
import android.graphics.RenderNode
import android.hardware.HardwareBuffer
import android.media.ImageReader
import android.os.Build
import android.os.Debug
import android.os.SystemClock
import android.util.TypedValue
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.*
import org.junit.Assume.assumeTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.nio.ByteBuffer
import java.security.MessageDigest

/** Measures the production native paint bridge; all probes live in androidTest or Debug-only native code. */
@RunWith(AndroidJUnit4::class)
class MarklineJniGlyphBenchmarkTest {
    private external fun nJniStats(reset: Boolean, enabled: Boolean): LongArray

    @Test fun recordsProductionGlyphJniCostsAndGpuPixels() {
        assumeTrue(Build.VERSION.SDK_INT >= 31)
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext
        MarklineEngine.init(context.applicationContext as Application)
        val output = JSONArray()
        val cases = listOf(
            "latin" to (0 until 60).joinToString("\n\n") { i ->
                "Section $i: consistent typography keeps **bold words $i** and *italic notes ${i * 7}* readable. Each request carries glyph positions for efficient rendering."
            },
            "cjk" to (0 until 60).joinToString("\n\n") { i ->
                "第 $i 段记录布局结果：中文标点、**粗体强调 ${i * 3}**与普通正文一起排版。我们核对每一次绘制的字体、字形、坐标以及最终显示结果。"
            },
            "mixed" to (0 until 60).joinToString("\n\n") { i ->
                "Row $i 中文 **bold ${i * 5}** 👩‍💻 café é नमस्ते สวัสดี مرحبا שלום. Different fonts must keep their generation and positions."
            }
        )
        for ((name, source) in cases) {
            val width = 900
            val height = 1500
            val document = requireNotNull(MarklineEngine.buildDocument(MarklineParam(source,
                MLSize(width.toFloat(), TypedValue.COMPLEX_UNIT_PX), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))))
            try {
                instrumentation.runOnMainSync {
                    val node = RenderNode("JNI benchmark $name").apply { setPosition(0, 0, width, height) }
                    val reader = ImageReader.newInstance(width, height, PixelFormat.RGBA_8888, 3,
                        HardwareBuffer.USAGE_GPU_SAMPLED_IMAGE or HardwareBuffer.USAGE_GPU_COLOR_OUTPUT)
                    val renderer = HardwareRenderer().apply { setSurface(reader.surface); setContentRoot(node) }
                    val graphics = Graphics2D(context)
                    var lastThreadCpu = 0L
                    fun draw(): Long {
                        val cpuBegin = Debug.threadCpuTimeNanos()
                        val begin = System.nanoTime()
                        val canvas = node.beginRecording(width, height)
                        canvas.drawColor(Color.WHITE)
                        graphics.setCanvas(canvas)
                        try { assertTrue("$name paint must publish", document.paintFullPlan(graphics, 0, 0)) }
                        finally { node.endRecording() }
                        val nanos = System.nanoTime() - begin
                        lastThreadCpu = Debug.threadCpuTimeNanos() - cpuBegin
                        renderer.createRenderRequest().setWaitForPresent(true).syncAndDraw()
                        reader.acquireLatestImage()?.close()
                        return nanos
                    }
                    try {
                        val first = draw()
                        repeat(6) { draw() }
                        val times = LongArray(15)
                        val threadTimes = LongArray(15)
                        val beforeBytes = Debug.getRuntimeStat("art.gc.bytes-allocated")?.toLong() ?: 0L
                        for (i in times.indices) { times[i] = draw(); threadTimes[i] = lastThreadCpu }
                        val afterBytes = Debug.getRuntimeStat("art.gc.bytes-allocated")?.toLong() ?: 0L
                        if (com.tsuijunxi.markline.BuildConfig.DEBUG) nJniStats(true, true)
                        draw()
                        val stats = if (com.tsuijunxi.markline.BuildConfig.DEBUG) nJniStats(false, false) else LongArray(5)
                        // One additional real GPU frame for a deterministic image fingerprint.
                        val canvas = node.beginRecording(width, height)
                        canvas.drawColor(Color.WHITE)
                        graphics.setCanvas(canvas)
                        try { assertTrue(document.paintFullPlan(graphics, 0, 0)) }
                        finally { node.endRecording() }
                        renderer.createRenderRequest().setWaitForPresent(true).syncAndDraw()
                        val deadline = SystemClock.uptimeMillis() + 2000
                        var image = reader.acquireLatestImage()
                        while (image == null && SystemClock.uptimeMillis() < deadline) {
                            SystemClock.sleep(5)
                            image = reader.acquireLatestImage()
                        }
                        val acquired = requireNotNull(image)
                        val hardware = requireNotNull(Bitmap.wrapHardwareBuffer(acquired.hardwareBuffer!!, null))
                        val bitmap = requireNotNull(hardware.copy(Bitmap.Config.ARGB_8888, false))
                        val pixels = IntArray(width * height)
                        bitmap.getPixels(pixels, 0, width, 0, 0, width, height)
                        assertTrue("$name needs visible text", pixels.count { it != Color.WHITE } > 1000)
                        val hash = MessageDigest.getInstance("SHA-256").digest(ByteBuffer.allocate(pixels.size * 4).apply {
                            for (pixel in pixels) putInt(pixel)
                        }.array()).joinToString("") { "%02x".format(it) }
                        bitmap.recycle(); hardware.recycle(); acquired.close()
                        val sorted = times.sorted()
                        output.put(JSONObject().apply {
                            put("case", name); put("firstCpuMs", first / 1e6)
                            put("medianCpuMs", sorted[sorted.size / 2] / 1e6)
                            put("cpuMs", JSONArray(times.map { it / 1e6 }))
                            put("threadCpuMs", JSONArray(threadTimes.map { it / 1e6 }))
                            put("medianThreadCpuMs", threadTimes.sorted()[threadTimes.size / 2] / 1e6)
                            put("managedBytesPerRedraw", (afterBytes - beforeBytes) / times.size)
                            put("jniCalls", stats[0]); put("jniArrays", stats[1]); put("jniStrings", stats[2])
                            put("jniCopiedBytes", stats[3]); put("jniPrepareMs", stats[4] / 1e6)
                            put("rgbaSha256", hash)
                        })
                    } finally {
                        if (com.tsuijunxi.markline.BuildConfig.DEBUG) nJniStats(false, false)
                        graphics.discardTextRenderTransaction(); graphics.releaseCommittedTextBitmap()
                        renderer.destroy(); reader.close(); node.discardDisplayList()
                    }
                }
            } finally { document.close() }
        }
        val label = InstrumentationRegistry.getArguments().getString("label") ?: "current"
        val dir = File(context.getExternalFilesDir(null), "markline-jni-glyph").apply { mkdirs() }
        val result = JSONObject().apply {
            put("device", Build.MODEL); put("build", if (com.tsuijunxi.markline.BuildConfig.DEBUG) "Debug" else "Release"); put("cpuTiming", "recording production native paint; GPU present excluded")
            put("cases", output)
        }
        File(dir, "$label.json").writeText(result.toString(2))
        println("MARKLINE_JNI_RESULT $result")
    }
}
