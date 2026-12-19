//
//  MarklineEngine.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.runtime.DocumentBuildSession
import com.tsuijunxi.markline.native_.runtime.MarklineNativeHandleDomainTelemetry
import com.tsuijunxi.markline.native_.runtime.MarklineNativeHandleTelemetry

import com.tsuijunxi.markline.BuildConfig
import androidx.annotation.Keep
import android.app.Application
import android.content.ComponentCallbacks2
import android.content.res.Configuration
import com.tsuijunxi.markline.native_.graphic.AndroidSystemFontCatalog
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import android.os.Handler
import android.os.Looper
import java.util.concurrent.CopyOnWriteArrayList
import com.tsuijunxi.markline.native_.graphic.AndroidFontCatalogHost
import com.tsuijunxi.markline.native_.graphic.AndroidFontFaceManifest

interface OnParseErrorListener {
    /** Reports the failing input and diagnostic message on the main thread. */
    fun onParseError(parseContent: String, errorMsg: String)
}

interface CustomConfigInjector {
    /** Applies global defaults during initialization, before document builds begin. */
    fun injectLayoutConfig()
}

/** Process-wide services. Initialize before use; stop active work before releasing the engine. */
@Keep
object MarklineEngine {
    internal var application: Application? = null
        private set
    private var memoryCallbacksRegistered = false
    @Volatile private var imageLoaderFactory: IImageLoader? = null
    /** Enables diagnostic logging; configure before starting concurrent requests. */
    var debugMode = false

    /** Registers the application image pipeline for subsequent image requests. */
    fun registerImageLoader(imageLoader: IImageLoader) {
        imageLoaderFactory = imageLoader
    }

    /** Registers asset-backed font faces after initialization; returns whether the catalog accepted them. */
    @JvmStatic
    fun registerFontFaces(faces: List<MarklineFontFace>): Boolean {
        requireInitialized()
        return AndroidFontCatalogHost.register(faces.map {
            AndroidFontFaceManifest(it.family, it.assetPath, faceIndex = it.faceIndex,
                weight = it.weight, italic = it.italic, defaultSans = it.defaultSans,
                emoji = it.emoji, scripts = it.scripts, locales = it.locales)
        })
    }

    /** Registers regular and optional semibold/bold asset files for one family; returns registration success. */
    @JvmStatic
    fun registerFont(family: String, regularAssetPath: String, semiBoldAssetPath: String = "", boldAssetPath: String = ""): Boolean {
        val faces = mutableListOf(MarklineFontFace(family, regularAssetPath, weight = 400))
        if (semiBoldAssetPath.isNotBlank()) faces += MarklineFontFace(family, semiBoldAssetPath, weight = 600)
        if (boldAssetPath.isNotBlank()) faces += MarklineFontFace(family, boldAssetPath, weight = 700)
        return registerFontFaces(faces)
    }

    /** Sets configuration applied during engine initialization; register before MarklineEngine.init(application). */
    fun registerCustomConfigInjector(injector : CustomConfigInjector) {
        customLayoutConfigInjector = injector
    }


    /** Returns the registered image loader, or null if none has been installed. */
    fun getImageLoader(): IImageLoader? {
        return imageLoaderFactory
    }

    private var customLayoutConfigInjector : CustomConfigInjector? = null
    private val onParseErrorListeners = CopyOnWriteArrayList<OnParseErrorListener>()
    private val imageSizeListeners = CopyOnWriteArrayList<(String) -> Unit>()
    private val mainHandler = Handler(Looper.getMainLooper())

    /** Adds a listener once; notifications run on the main thread. */
    fun addOnParseErrorListener(listener: OnParseErrorListener) {
        if (!onParseErrorListeners.contains(listener)) {
            onParseErrorListeners.add(listener)
        }
    }

    /** Removes a previously registered parse-error listener. */
    fun removeOnParseErrorListener(listener: OnParseErrorListener) {
        onParseErrorListeners.remove(listener)
    }

    internal fun addImageSizeListener(listener: (String) -> Unit) { imageSizeListeners.addIfAbsent(listener) }

    internal fun removeImageSizeListener(listener: (String) -> Unit) { imageSizeListeners.remove(listener) }

    internal fun publishImageIntrinsicSize(resourceId: String, width: Int, height: Int) {
        if (resourceId.isBlank() || width <= 0 || height <= 0 || !nPublishImageIntrinsicSize(resourceId, width.toDouble(), height.toDouble())) return
        val notify = { imageSizeListeners.forEach { it(resourceId) } }
        if (Looper.myLooper() == Looper.getMainLooper()) notify() else mainHandler.post(notify)
    }

    /** Whether native initialization has completed; release resets this flag. */
    @Volatile
    var isInitialized = false
        private set

    /** Initializes the native engine, application services and system fonts once. */
    @JvmStatic
    @Synchronized
    fun init(application: Application) {
        this.application = application
        if (!isInitialized) {
            System.loadLibrary("markline")
            nInit()
            customLayoutConfigInjector?.injectLayoutConfig()
            isInitialized = true
            AndroidSystemFontCatalog.installIfAvailable()
        }
        if (memoryCallbacksRegistered) return
        application.registerComponentCallbacks(object : ComponentCallbacks2 {
            override fun onTrimMemory(level: Int) {
                if (level >= ComponentCallbacks2.TRIM_MEMORY_RUNNING_LOW) Graphics2D.trimTextRenderMemory()
            }
            override fun onLowMemory() = Graphics2D.trimTextRenderMemory()
            override fun onConfigurationChanged(newConfig: Configuration) = Unit
        })
        memoryCallbacksRegistered = true
    }

    /** Shuts down native registries. Stop work and release views/documents before global shutdown. */
    @Synchronized
    fun release() {
        if (!isInitialized) return
        nFree()
        isInitialized = false
    }

    internal fun requireInitialized() {
        check(isInitialized) {
            "Markline is not initialized. Call MarklineEngine.init(application) before using it."
        }
    }

    /** Reports the failing input and diagnostic message on the main thread. */
    @JvmStatic
    fun onParseError(parseContent: String, errorMsg: String) {
        if (Looper.myLooper() != Looper.getMainLooper()) {
            mainHandler.post { onParseError(parseContent, errorMsg) }
            return
        }
        for (onParseErrorListener in onParseErrorListeners) {
            onParseErrorListener.onParseError(parseContent, errorMsg)
        }
    }

    /** Builds synchronously on the calling thread; the caller owns and closes the result. */
    @JvmStatic
    fun buildDocument(param: MarklineParam): MarklineDocument? {
        requireInitialized()
        return DocumentBuildSession(param).build()
    }

    /** Checks parser acceptance synchronously; does not build layout or verify native drawing resources. */
    @JvmStatic
    fun canParse(content: String): Boolean {
        requireInitialized()
        return nCanParse(content)
    }

    /** Debug-only registry diagnostics; Release returns an empty schema-compatible snapshot without JNI. */
    @JvmStatic
    internal fun nativeHandleTelemetry(): MarklineNativeHandleTelemetry {
        val values = if (BuildConfig.DEBUG) nNativeHandleTelemetry() else longArrayOf(2L)
        fun domain(offset: Int) = MarklineNativeHandleDomainTelemetry(
            values.getOrElse(offset) { 0L }, values.getOrElse(offset + 1) { 0L },
            values.getOrElse(offset + 2) { 0L }, values.getOrElse(offset + 3) { 0L },
            values.getOrElse(offset + 4) { 0L }, values.getOrElse(offset + 5) { 0L },
            values.getOrElse(offset + 6) { 0L })
        return MarklineNativeHandleTelemetry(values.getOrElse(0) { 1L },
            domain(1), domain(8), domain(15), domain(22))
    }

    private external fun nInit()

    private external fun nFree()

    private external fun nCanParse(content: String): Boolean

    private external fun nNativeHandleTelemetry(): LongArray

    private external fun nPublishImageIntrinsicSize(resourceId: String, width: Double, height: Double): Boolean
}
