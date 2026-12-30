package com.tsuijunxi.markline.native_.plugin

import android.util.TypedValue
import androidx.annotation.Keep
import com.tsuijunxi.markline.api.*
import com.tsuijunxi.markline.native_.utils.IView
import java.io.Closeable
import com.tsuijunxi.markline.native_.utils.screenDensity

@Keep
internal class NativePreparedCustomElement(product: PreparedCustomElement, provider: CustomElementProvider,
    request: CustomElementRequest, context: CustomElementContext) {
    @JvmField val dimensions = product.nativeDimensions
    @JvmField val bitmap = product.bitmap
    @JvmField val accessibilityText = product.accessibilityText
    @JvmField val view: IView? = if (product.factory == null) null else DeferredCustomElementView(provider, request, product,
        listOf(context.fontName, context.fontSize, context.fontStyle, context.foregroundColor, context.backgroundColor, context.rasterScale))
}

/** The native holder is pinned by documents; closing releases only this handle. */
@Keep
internal class CustomElementProviderManager(registrations: List<CustomElementRegistration>,
    @JvmField val foregroundColor: Int, @JvmField val backgroundColor: Int) : Closeable {
    @JvmField val rasterScale = screenDensity.toDouble()
    private val bindings = registrations.associateBy { it.key }
    var nPtr: Long = nCreate(this)
        private set

    init {
        try {
            require(nPtr != 0L) { "Cannot allocate CustomElement provider handle" }
            bindings.values.forEach {
                nRegister(nPtr, it.key.kind.ordinal, it.key.tag, it.structure.ordinal, it.provider.concurrent, it.reuseFormula)
            }
        } catch (error: Throwable) { close(); throw error }
    }

    fun declareElement(request: CustomElementRequest): Array<String>? {
        val result = requireNotNull(bindings[request.key]).provider.declaration(request)
        return if (result.handled) arrayOf(result.markdownIdentifier, result.markdownSource) else null
    }

    fun prepareElement(request: CustomElementRequest, context: CustomElementContext): NativePreparedCustomElement? {
        try {
            val provider = requireNotNull(bindings[request.key]).provider
            val result = provider.prepare(request, context) ?: return null
            return NativePreparedCustomElement(result, provider, request, context)
        } finally { context.expire() }
    }

    fun builtinImage(attributes: Map<String, String>, width: Double, height: Double): IView = CustomImageView(
        MLSize(width.toFloat(), TypedValue.COMPLEX_UNIT_DIP), MLSize(height.toFloat(), TypedValue.COMPLEX_UNIT_DIP),
        MLSize(0f, TypedValue.COMPLEX_UNIT_DIP), attributes["src"].orEmpty(), attributes["alt"].orEmpty())

    @Synchronized override fun close() {
        if (nPtr == 0L) return
        nFinalize(nPtr); nPtr = 0L
    }

    private external fun nCreate(manager: CustomElementProviderManager): Long
    private external fun nRegister(handle: Long, kind: Int, tag: String, structure: Int, concurrent: Boolean, reuseFormula: Boolean)
    private external fun nFinalize(handle: Long)
}
