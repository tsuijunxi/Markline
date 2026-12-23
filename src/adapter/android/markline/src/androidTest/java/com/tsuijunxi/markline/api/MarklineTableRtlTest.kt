//
//  MarklineTableRtlTest.kt
//  Markline
//
//  Created by tsuijunxi on 12/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.util.Log
import android.util.TypedValue
import android.view.View
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import kotlin.math.ceil

@RunWith(AndroidJUnit4::class)
class MarklineTableRtlTest {
    @Test fun arabicCellPaintAndSelectionStayInsideItsColumn() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(context)
        for (width in listOf(320f, 180f)) for (alignment in listOf("---", ":---", ":---:", "---:")) {
            val source = "| Name | Direction | State |\n| $alignment | --- | --- |\n" +
                "| Latin | LTR | ready |\n| العربية | RTL | fallback |\n| 中文 | LTR | shaped |"
            val param = MarklineParam(source, MLSize(width, TypedValue.COMPLEX_UNIT_DIP),
                MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
            requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
                val cells = document.getAccessibilityNodes().filter { it.role == MarklineAccessibilityRole.TABLE_CELL }
                    .sortedWith(compareBy({ it.y }, { it.x }))
                assertEquals(12, cells.size)
                val cell = cells[6]
                val match = document.findText("العربية").single()
                val fragment = match.fragments.single()
                Log.i("MarklineTableRtl", "width=$width align=$alignment cell=${cell.x},${cell.width} text=${fragment.x},${fragment.width}")
                lateinit var view: MarklineView
                instrumentation.runOnMainSync {
                    view = MarklineView(context)
                    view.mountDocument(document)
                }
                try {
                    instrumentation.runOnMainSync {
                        val pixelsWide = ceil(width * screenDensity.toDouble()).toInt()
                        val pixelsHigh = ceil(document.getHeight() * screenDensity.toDouble()).toInt().coerceAtLeast(1)
                        view.measure(View.MeasureSpec.makeMeasureSpec(pixelsWide, View.MeasureSpec.EXACTLY),
                            View.MeasureSpec.makeMeasureSpec(pixelsHigh, View.MeasureSpec.EXACTLY))
                        view.layout(0, 0, pixelsWide, pixelsHigh)
                        val bitmap = Bitmap.createBitmap(pixelsWide, pixelsHigh, Bitmap.Config.ARGB_8888)
                        try {
                            view.draw(Canvas(bitmap))
                            if (width == 320f && alignment == "---") {
                                File(context.getExternalFilesDir(null), "table-rtl.png").outputStream().use {
                                    bitmap.compress(Bitmap.CompressFormat.PNG, 100, it)
                                }
                            }
                            assertTrue("Arabic selection must start inside its cell", fragment.x >= cell.x - 0.1f)
                            assertTrue("Arabic selection must end inside its cell", fragment.x + fragment.width <= cell.x + cell.width + 0.1f)
                            assertTrue(fragment.y >= cell.y - 0.1f)
                            assertTrue(fragment.y + fragment.height <= cell.y + cell.height + 0.1f)
                            var darkPixels = 0
                            val left = ((cell.x + 3) * screenDensity).toInt().coerceIn(0, pixelsWide)
                            val right = ((cell.x + cell.width - 3) * screenDensity).toInt().coerceIn(0, pixelsWide)
                            val top = ((cell.y + 3) * screenDensity).toInt().coerceIn(0, pixelsHigh)
                            val bottom = ((cell.y + cell.height - 3) * screenDensity).toInt().coerceIn(0, pixelsHigh)
                            for (y in top until bottom) for (x in left until right) {
                                val color = bitmap.getPixel(x, y)
                                if (Color.alpha(color) > 0 && Color.red(color) < 100 && Color.green(color) < 100 && Color.blue(color) < 100) ++darkPixels
                            }
                            assertTrue("Arabic glyphs must be visible inside their own cell", darkPixels > 0)
                            Log.i("MarklineTableRtl", "width=$width align=$alignment darkPixels=$darkPixels")
                        } finally { bitmap.recycle() }
                    }
                } finally { instrumentation.runOnMainSync { view.release() } }
            }
        }
    }
}
