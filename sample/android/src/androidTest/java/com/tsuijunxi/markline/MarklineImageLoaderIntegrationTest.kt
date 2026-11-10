//
//  MarklineImageLoaderIntegrationTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.app.Application
import android.graphics.Bitmap
import android.graphics.Color
import android.net.Uri
import android.util.TypedValue
import android.widget.ImageView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.IImageLoader
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineInitializer
import com.tsuijunxi.markline.native_.plugin.CustomImageView
import com.tsuijunxi.markline.native_.utils.RetryImageLayout
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File

@RunWith(AndroidJUnit4::class)
class MarklineImageLoaderIntegrationTest {
    @Test fun glideLoadsIntoTheMeasuredDetachedRequestReceiver() {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext
        MarklineInitializer.init(context.applicationContext as Application)
        val file = File.createTempFile("markline-image-", ".png", context.cacheDir)
        val bitmap = Bitmap.createBitmap(80, 40, Bitmap.Config.ARGB_8888).apply { eraseColor(Color.GREEN) }
        file.outputStream().use { bitmap.compress(Bitmap.CompressFormat.PNG, 100, it) }
        bitmap.recycle()
        val previous = MarklineEngine.getImageLoader()
        var receiver: ImageView? = null
        var reportedWidth = 0
        var reportedHeight = 0
        lateinit var host: RetryImageLayout
        var created = false
        val proxy = object : IImageLoader, IImageLoader.Cancellable {
            override fun load(imageview: ImageView, url: String, callback: IImageLoader.ILoadResult?) {
                receiver = imageview
                MarklineImageLoader.load(imageview, url, object : IImageLoader.ILoadResult {
                    override fun onLoadFailed() { callback?.onLoadFailed() }
                    override fun onLoadSuccess() { callback?.onLoadSuccess() }
                    override fun onLoadSuccess(intrinsicWidth: Int, intrinsicHeight: Int) {
                        reportedWidth = intrinsicWidth; reportedHeight = intrinsicHeight
                        callback?.onLoadSuccess(intrinsicWidth, intrinsicHeight)
                    }
                })
            }
            override fun cancel(imageview: ImageView) { MarklineImageLoader.cancel(imageview) }
        }
        MarklineEngine.registerImageLoader(proxy)
        val owner = CustomImageView(MLSize(160f, TypedValue.COMPLEX_UNIT_DIP), MLSize(90f, TypedValue.COMPLEX_UNIT_DIP), MLSize(0f, TypedValue.COMPLEX_UNIT_DIP), Uri.fromFile(file).toString())
        try {
            instrumentation.runOnMainSync { host = owner.getAndroidView(context) as RetryImageLayout; created = true }
            val deadline = System.nanoTime() + 10_000_000_000L
            var loaded = false
            while (!loaded && System.nanoTime() < deadline) {
                instrumentation.runOnMainSync { loaded = host.imageView.drawable != null }
                if (!loaded) Thread.sleep(20)
            }
            assertTrue("Glide never completed for an unattached receiver", loaded)
            instrumentation.runOnMainSync {
                assertNotSame(host.imageView, receiver)
                assertEquals(80, reportedWidth)
                assertEquals(40, reportedHeight)
                assertNull(receiver?.parent)
                assertTrue(requireNotNull(receiver).width > 0)
                val result = Bitmap.createBitmap(160, 90, Bitmap.Config.ARGB_8888)
                host.imageView.layout(0, 0, 160, 90)
                host.imageView.draw(android.graphics.Canvas(result))
                assertEquals(Color.GREEN, result.getPixel(80, 45))
                result.recycle()
            }
        } finally {
            instrumentation.runOnMainSync { if (created) host.imageView.setImageDrawable(null); receiver?.let { MarklineImageLoader.cancel(it) } }
            MarklineEngine.registerImageLoader(previous ?: MarklineImageLoader)
            file.delete()
        }
    }
}
