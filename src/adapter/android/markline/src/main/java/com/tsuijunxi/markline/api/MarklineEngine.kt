package com.tsuijunxi.markline.api

import androidx.annotation.Keep
import android.os.Handler
import android.os.Looper
import java.util.concurrent.CopyOnWriteArrayList
import com.tsuijunxi.markline.native_.graphic.AndroidFontCatalogHost
import com.tsuijunxi.markline.native_.graphic.AndroidFontFaceManifest

/**
 * @Author: tsuijunxi
 * @Date:   2023/04/06
 */

interface OnParseErrorListener {
    fun onParseError(parseContent: String, errorMsg: String)
}

interface CustomConfigInjector {
    fun injectLayoutConfig()
}

data class MarklineNativeHandleDomainTelemetry(
    val live: Long,
    val inserted: Long,
    val capacityRejected: Long,
    val removed: Long,
    val invalidRemove: Long,
    val drained: Long,
    val drainCalls: Long
)

data class MarklineNativeHandleTelemetry(
    val schemaVersion: Long,
    val builder: MarklineNativeHandleDomainTelemetry,
    val document: MarklineNativeHandleDomainTelemetry,
    val customGenerator: MarklineNativeHandleDomainTelemetry,
    val stream: MarklineNativeHandleDomainTelemetry
)

@Keep
object MarklineEngine {
    @Volatile private var imageLoaderFactory: IImageLoader? = null
    var debugMode = false

    fun registerImageLoader(imageLoader: IImageLoader) {
        imageLoaderFactory = imageLoader
    }

    @JvmStatic
    fun registerFontFaces(faces: List<MarklineFontFace>): Boolean {
        requireInitialized()
        return AndroidFontCatalogHost.register(faces.map {
            AndroidFontFaceManifest(it.family, it.assetPath, faceIndex = it.faceIndex,
                weight = it.weight, italic = it.italic, defaultSans = it.defaultSans,
                emoji = it.emoji, scripts = it.scripts, locales = it.locales)
        })
    }

    @JvmStatic
    fun registerFont(family: String, regularAssetPath: String, semiBoldAssetPath: String = "", boldAssetPath: String = ""): Boolean {
        val faces = mutableListOf(MarklineFontFace(family, regularAssetPath, weight = 400))
        if (semiBoldAssetPath.isNotBlank()) faces += MarklineFontFace(family, semiBoldAssetPath, weight = 600)
        if (boldAssetPath.isNotBlank()) faces += MarklineFontFace(family, boldAssetPath, weight = 700)
        return registerFontFaces(faces)
    }

    fun registerCustomConfigInjector(injector : CustomConfigInjector) {
        customLayoutConfigInjector = injector
    }


    fun getImageLoader(): IImageLoader? {
        return imageLoaderFactory
    }

    private var customLayoutConfigInjector : CustomConfigInjector? = null
    private val onParseErrorListeners = CopyOnWriteArrayList<OnParseErrorListener>()
    private val imageSizeListeners = CopyOnWriteArrayList<(String) -> Unit>()
    private val mainHandler = Handler(Looper.getMainLooper())

    fun addOnParseErrorListener(listener: OnParseErrorListener) {
        if (!onParseErrorListeners.contains(listener)) {
            onParseErrorListeners.add(listener)
        }
    }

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

    @Volatile
    var isInitialized = false
        private set

    @Synchronized
    fun init() {
        if (isInitialized) return
        nInit();
        customLayoutConfigInjector?.injectLayoutConfig()
        isInitialized = true
    }

    @Synchronized
    fun release() {
        if (!isInitialized) return
        nFree()
        isInitialized = false
    }

    internal fun requireInitialized() {
        check(isInitialized) {
            "Markline is not initialized. Call MarklineInitializer.init(application) before using it."
        }
    }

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
        return MarklineDocumentBuilder(param).build()
    }

    @JvmStatic
    fun canParse(content: String): Boolean {
        requireInitialized()
        return nCanParse(content)
    }

    @JvmStatic
    fun nativeHandleTelemetry(): MarklineNativeHandleTelemetry {
        val values = nNativeHandleTelemetry()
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
