//
//  MarklineTableImageTest.kt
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
import android.graphics.drawable.ColorDrawable
import android.util.Log
import android.util.TypedValue
import android.view.View
import android.view.ViewGroup
import android.widget.ImageView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.native_.utils.RetryImageLayout
import com.tsuijunxi.markline.native_.utils.screenDensity
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import kotlin.math.ceil

@RunWith(AndroidJUnit4::class)
class MarklineTableImageTest {
    private fun images(root: View): List<RetryImageLayout> = when (root) {
        is RetryImageLayout -> listOf(root)
        is ViewGroup -> (0 until root.childCount).flatMap { images(root.getChildAt(it)) }
        else -> emptyList()
    }

    @Test fun tableImagesAreMeasuredAndVisibleAfterLoading() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext.applicationContext as Application
        MarklineEngine.init(context)
        val previous = MarklineEngine.getImageLoader()
        val requests = mutableListOf<Pair<ImageView, IImageLoader.ILoadResult>>()
        MarklineEngine.registerImageLoader(object : IImageLoader {
            override fun load(imageview: ImageView, url: String, callback: IImageLoader.ILoadResult?) {
                requests.add(imageview to requireNotNull(callback))
            }
        })
        try {
            for (small in listOf(true, false)) {
                requests.clear()
                val imageWidth = if (small) 90 else 960
                val imageHeight = if (small) 60 else 640
                val source = "| Image | Description |\n| --- | --- |\n" +
                    "| <img src=\"https://example.com/table-$small.png\" width=\"$imageWidth\" height=\"$imageHeight\" alt=\"preview\"> | preview |"
                val param = MarklineParam(source, MLSize(320f, TypedValue.COMPLEX_UNIT_DIP),
                    MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))
                requireNotNull(MarklineEngine.buildDocument(param)).use { document ->
                    assertEquals(1, document.attachmentViews.size)
                    assertEquals(1, document.getBlockContainers().size)
                    lateinit var view: MarklineView
                    instrumentation.runOnMainSync {
                        view = MarklineView(context)
                        view.mountDocument(document)
                    }
                    fun paint(): Bitmap {
                        val width = ceil(320 * screenDensity.toDouble()).toInt()
                        val height = ceil(document.getHeight() * screenDensity.toDouble()).toInt().coerceAtLeast(1)
                        view.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY),
                            View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
                        view.layout(0, 0, width, height)
                        return Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888).also { view.draw(Canvas(it)) }
                    }
                    try {
                        instrumentation.runOnMainSync {
                            // The first paint mounts attachments; the next layout must measure them.
                            paint().recycle()
                            paint().recycle()
                            assertEquals("One request must survive repeated paints", 1, requests.size)
                            val host = images(view).single()
                            assertTrue("Table image must have a measured width", host.width > 0)
                            assertTrue("Table image must have a measured height", host.height > 0)
                            assertEquals(host.layoutParams.width, host.width)
                            assertEquals(host.layoutParams.height, host.height)
                            assertEquals(host.width, host.imageView.width)
                            assertEquals(host.height, host.imageView.height)
                            if (small) {
                                assertEquals(ceil(90 * screenDensity.toDouble()).toInt(), host.width)
                                assertEquals(ceil(60 * screenDensity.toDouble()).toInt(), host.height)
                            }
                            requests.single().let { (receiver, callback) ->
                                receiver.setImageDrawable(ColorDrawable(Color.GREEN))
                                callback.onLoadSuccess(imageWidth, imageHeight)
                            }
                        }
                        instrumentation.waitForIdleSync()
                        instrumentation.runOnMainSync {
                            val bitmap = paint()
                            try {
                                val host = images(view).single()
                                assertEquals(RetryImageLayout.LoadState.Loaded, host.loadState)
                                assertNotNull(host.imageView.drawable)
                                var greenPixels = 0
                                for (y in 0 until bitmap.height) for (x in 0 until bitmap.width) {
                                    if (bitmap.getPixel(x, y) == Color.GREEN) ++greenPixels
                                }
                                assertTrue("Loaded table image must produce visible pixels", greenPixels > 0)
                                Log.i("MarklineTableImage", "small=$small size=${host.width}x${host.height} greenPixels=$greenPixels")
                                File(context.getExternalFilesDir(null), "table-image-$small.png").outputStream().use {
                                    bitmap.compress(Bitmap.CompressFormat.PNG, 100, it)
                                }
                            } finally { bitmap.recycle() }
                        }
                    } finally { instrumentation.runOnMainSync { view.release() } }
                }
            }
        } finally {
            if (previous != null) MarklineEngine.registerImageLoader(previous)
            else MarklineEngine::class.java.getDeclaredField("imageLoaderFactory").let {
                it.isAccessible = true
                it.set(null, null)
            }
        }
    }
}
