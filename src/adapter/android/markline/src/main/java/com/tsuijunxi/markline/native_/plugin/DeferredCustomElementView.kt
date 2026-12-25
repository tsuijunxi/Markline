package com.tsuijunxi.markline.native_.plugin

import android.content.Context
import android.os.Looper
import android.util.TypedValue
import android.view.View
import com.tsuijunxi.markline.api.*

/** A publication owns this wrapper. UI is created only when mounted on main. */
internal class DeferredCustomElementView(private val provider: CustomElementProvider,
    private val request: CustomElementRequest, private val product: PreparedCustomElement,
    private val appearance: List<Any>) : CustomBaseView(
    MLSize(product.size.width.toFloat(), TypedValue.COMPLEX_UNIT_DIP),
    MLSize(product.size.height.toFloat(), TypedValue.COMPLEX_UNIT_DIP),
    MLSize(product.size.depth.toFloat(), TypedValue.COMPLEX_UNIT_DIP)) {

    internal fun matches(other: DeferredCustomElementView): Boolean = provider === other.provider &&
        request.key == other.request.key && request.attributes == other.request.attributes &&
        request.body == other.request.body && product.revision == other.product.revision &&
        product.size == other.product.size && product.markdownRect == other.product.markdownRect && appearance == other.appearance

    override fun getAndroidView(context: Context): View {
        check(Looper.myLooper() == Looper.getMainLooper()) { "CustomElement View access requires main" }
        return super.getAndroidView(context)
    }

    override fun createAndroidView(context: Context): View {
        check(Looper.myLooper() == Looper.getMainLooper()) { "CustomElement View creation requires main" }
        val child = requireNotNull(product.factory)(context, product.size, product.markdownRect)
        val rect = product.markdownRect
        return if (rect.width > 0 && rect.height > 0) CustomContainerChromeView(context,
            rect, child) else child
    }
}
