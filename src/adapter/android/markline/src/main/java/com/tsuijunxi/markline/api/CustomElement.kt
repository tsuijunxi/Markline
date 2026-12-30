package com.tsuijunxi.markline.api

import android.content.Context
import android.graphics.Bitmap
import android.view.View
import androidx.annotation.Keep
import java.lang.ref.ReferenceQueue
import java.lang.ref.WeakReference
import java.util.Collections
import java.util.Locale

enum class CustomElementKind { Tag, Image, LaTeX }
enum class CustomElementStructure { Inline, Block, MarkdownContainer }
enum class CustomElementStatus { Ready, Pending, Unsupported, Failed, Cancelled }

data class CustomElementKey private constructor(val kind: CustomElementKind, val tag: String) {
    init {
        require(if (kind == CustomElementKind.Tag) tag != "img" && tag.length <= 128 && Regex("[a-z][a-z0-9_-]*").matches(tag) else tag.isEmpty()) {
            "Invalid CustomElement key"
        }
    }
    companion object {
        val Image = CustomElementKey(CustomElementKind.Image, "")
        val LaTeX = CustomElementKey(CustomElementKind.LaTeX, "")
        fun tag(name: String): CustomElementKey {
            val tag = name.toLowerCase(Locale.ROOT)
            require(tag.length <= 128 && Regex("[a-z][a-z0-9_-]*").matches(tag)) { "Invalid CustomElement tag" }
            return if (tag == "img") Image else CustomElementKey(CustomElementKind.Tag, tag)
        }
    }
}

data class CustomElementSize(val width: Double, val height: Double, val depth: Double = 0.0) {
    val totalHeight: Double get() = height + depth
}

data class CustomElementRect(val x: Double, val y: Double, val width: Double, val height: Double) {
    companion object { val Empty = CustomElementRect(0.0, 0.0, 0.0, 0.0) }
}

/** Owned request. Offsets address UTF-8 bytes in the owning Markdown region. */
@Keep
class CustomElementRequest internal constructor(kind: Int, tag: String, structure: Int,
    attributes: Map<String, String>, val body: String, val identifier: String,
    val sourceStart: Int, val sourceEnd: Int, val displayMath: Boolean) {
    val kind = CustomElementKind.values()[kind]
    val structure = CustomElementStructure.values()[structure]
    val key = when (this.kind) {
        CustomElementKind.Image -> CustomElementKey.Image
        CustomElementKind.LaTeX -> CustomElementKey.LaTeX
        CustomElementKind.Tag -> CustomElementKey.tag(tag)
    }
    val attributes: Map<String, String> = Collections.unmodifiableMap(LinkedHashMap(attributes))
}

/** Build-thread-only access. Native View creation belongs in the prepared factory. */
@Keep
class CustomElementContext internal constructor(dimensions: DoubleArray, val fontName: String,
    val fontStyle: Int, val foregroundColor: Int, val backgroundColor: Int, private var handle: Long) {
    val minimumWidth = dimensions[0]
    val maximumWidth = dimensions[1]
    val minimumHeight = dimensions[2]
    val maximumHeight = dimensions[3]
    val fontSize = dimensions[4]
    val rasterScale = dimensions[5]
    private val owner = Thread.currentThread()

    fun measureMarkdown(width: Double): CustomElementSize {
        check(handle != 0L && owner === Thread.currentThread()) { "CustomElement Markdown measurement unavailable or expired" }
        return CustomElementSize(width, nMeasure(handle, width))
    }

    internal fun expire() { handle = 0L }
    private external fun nMeasure(handle: Long, width: Double): Double
}

/** Only an explicit notHandled declaration delegates to an engine provider. */
data class CustomElementDeclaration(val handled: Boolean = true, val markdownIdentifier: String = "", val markdownSource: String = "") {
    companion object { val NotHandled = CustomElementDeclaration(false) }
}

typealias CustomElementViewFactory = (Context, CustomElementSize, CustomElementRect) -> View

/** Immutable prepared dimensions and either a lazy View factory or an immutable
 * Bitmap. The SDK snapshots bitmap pixels once; painting never invokes prepare.
 * Increment revision if the same input should replace an already mounted View. */
@Keep
class PreparedCustomElement private constructor(val size: CustomElementSize,
    val markdownRect: CustomElementRect, val accessibilityText: String, val status: CustomElementStatus,
    internal val factory: CustomElementViewFactory?, internal val bitmap: Bitmap?, val revision: Long) {
    @JvmField internal val nativeDimensions = doubleArrayOf(size.width, size.height, size.depth,
        markdownRect.x, markdownRect.y, markdownRect.width, markdownRect.height, status.ordinal.toDouble())

    companion object {
        fun hosted(size: CustomElementSize, markdownRect: CustomElementRect = CustomElementRect.Empty,
            accessibilityText: String = "", status: CustomElementStatus = CustomElementStatus.Ready,
            revision: Long = 0, factory: CustomElementViewFactory): PreparedCustomElement =
            PreparedCustomElement(size, markdownRect, accessibilityText, status, factory, null, revision)

        fun drawable(bitmap: Bitmap, size: CustomElementSize, markdownRect: CustomElementRect = CustomElementRect.Empty,
            accessibilityText: String = "", status: CustomElementStatus = CustomElementStatus.Ready): PreparedCustomElement {
            require(!bitmap.isRecycled)
            val snapshot = requireNotNull(bitmap.copy(Bitmap.Config.ARGB_8888, false)) { "Cannot snapshot CustomElement bitmap" }
            return PreparedCustomElement(size, markdownRect, accessibilityText, status, null, snapshot, 0)
        }
    }
}

/** Callbacks run on the build thread, serialized by default. Captures must be
 * immutable for the build/session lifetime. Returning null means failure. */
class CustomElementProvider(val declaration: (CustomElementRequest) -> CustomElementDeclaration = { CustomElementDeclaration() },
    val concurrent: Boolean = false, val prepare: (CustomElementRequest, CustomElementContext) -> PreparedCustomElement?)

// Only immutable inputs escape prepare. In particular, never retain a context,
// its measurement handle, or an Android View.
private data class FormulaKey(
    val id: String, val start: Int, val end: Int, val body: String, val display: Boolean,
    val attributes: Map<String, String>, val minWidth: Double, val maxWidth: Double,
    val minHeight: Double, val maxHeight: Double, val font: String, val size: Double,
    val style: Int, val scale: Double, val foreground: Int, val background: Int
)

private class LiveFormula(val key: FormulaKey, product: PreparedCustomElement,
    queue: ReferenceQueue<PreparedCustomElement>) : WeakReference<PreparedCustomElement>(product, queue)

// A private, unconditional declaration marks the opt-in path. Only this
// provider can bypass declaration callbacks in the native stream adapter.
private val cachedFormulaDeclaration: (CustomElementRequest) -> CustomElementDeclaration = { CustomElementDeclaration() }

internal val CustomElementProvider.cachesLatex: Boolean
    get() = !concurrent && declaration === cachedFormulaDeclaration

data class CustomElementRegistration(val key: CustomElementKey, val provider: CustomElementProvider,
    val structure: CustomElementStructure = CustomElementStructure.Inline) {
    init { require(key.kind == CustomElementKind.Tag || structure == CustomElementStructure.Inline) {
        "Image and LaTeX registrations use their intrinsic syntax structure"
    } }

    internal val reuseFormula: Boolean get() =
        key == CustomElementKey.LaTeX && provider.cachesLatex

    companion object {
        /** Use once per stream for deterministic hosted formulas. Recreate the
         * registration on external configuration changes. Main-body Views
         * may be created on demand and recreated after scrolling offscreen. */
        fun cachedLatex(prepare: (CustomElementRequest, CustomElementContext) -> PreparedCustomElement?): CustomElementRegistration {
            val live = HashMap<FormulaKey, LiveFormula>()
            val queue = ReferenceQueue<PreparedCustomElement>()
            // Provider callbacks are serialized. Remove only the expired entry,
            // since its key may have been populated again before GC enqueues it.
            return CustomElementRegistration(CustomElementKey.LaTeX, CustomElementProvider(cachedFormulaDeclaration) { request, context ->
                while (true) {
                    val old = queue.poll() as? LiveFormula ?: break
                    if (live[old.key] === old) live.remove(old.key)
                }
                if (request.sourceStart < 0) return@CustomElementProvider prepare(request, context)
                val key = FormulaKey(request.identifier, request.sourceStart, request.sourceEnd,
                    request.body, request.displayMath, request.attributes, context.minimumWidth, context.maximumWidth,
                    context.minimumHeight, context.maximumHeight, context.fontName, context.fontSize,
                    context.fontStyle, context.rasterScale, context.foregroundColor, context.backgroundColor)
                live[key]?.get() ?: prepare(request, context)?.also {
                    if (it.status == CustomElementStatus.Ready && it.factory != null)
                        live[key] = LiveFormula(key, it, queue)
                }
            })
        }
    }
}
