package com.tsuijunxi.markline.api

import android.graphics.Color
import android.util.TypedValue
import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.graphic.FontStyle
import com.tsuijunxi.markline.native_.utils.scaledDensity
import com.tsuijunxi.markline.native_.utils.screenDensity

/**
 * @Author: tsuijunxi
 * @Date:   2023/04/06
 */

@Keep
open class MarklineParam (
    val content: String,
    val maxWidth: MLSize,
    val fontSize: MLSize,
    val fontName: String = "sans",
    val fontStyle: Int = FontStyle.Regular.value,
    val lineHeightMultiple: Double = 0.35,
    val alignment: TexAlignment = TexAlignment.NATURAL,
    val foregroundColor: Int = Color.BLACK,
    val backgroundColor: Int = Color.TRANSPARENT,
    var enableSemanticContentRightToLeft : Boolean = false,
    val layoutStyle: MarklineStyle? = null
) {
    // Internal UTF-8 boundary carried only by streaming-document rebuilds.
    internal var presentationSourceEnd: Long = -1L

    protected var texWidth: Int = normalizeMetric(getSize(maxWidth), 1f, 1f, 32768f).toInt()
    protected var textSize: Float = normalizeMetric(getSize(fontSize), 14f, 1f, 512f)
    protected var alignValue: Int = alignment.value

    open fun withMaxWidth(value: MLSize): MarklineParam = MarklineParam(
        content = content,
        maxWidth = value,
        fontSize = fontSize,
        fontName = fontName,
        fontStyle = fontStyle,
        lineHeightMultiple = lineHeightMultiple,
        alignment = alignment,
        foregroundColor = foregroundColor,
        backgroundColor = backgroundColor,
        enableSemanticContentRightToLeft = enableSemanticContentRightToLeft,
        layoutStyle = layoutStyle
    ).also { it.presentationSourceEnd = presentationSourceEnd }

    open fun withContent(value: String): MarklineParam = MarklineParam(
        content = value,
        maxWidth = maxWidth,
        fontSize = fontSize,
        fontName = fontName,
        fontStyle = fontStyle,
        lineHeightMultiple = lineHeightMultiple,
        alignment = alignment,
        foregroundColor = foregroundColor,
        backgroundColor = backgroundColor,
        enableSemanticContentRightToLeft = enableSemanticContentRightToLeft,
        layoutStyle = layoutStyle
    )

    open fun withLayoutStyle(style: MarklineStyle): MarklineParam = MarklineParam(
        content, maxWidth, fontSize, fontName, fontStyle, lineHeightMultiple, alignment,
        foregroundColor, backgroundColor, enableSemanticContentRightToLeft, style
    ).also { it.presentationSourceEnd = presentationSourceEnd }

    fun logicalMaxWidth(): Double = normalizeMetric(getSize(maxWidth), 1f, 1f, 32768f).toDouble()

    companion object {

        /**
         * @return unit dip
         */
        fun getSize(texSize: MLSize): Float {
            return when (texSize.unit) {
                TypedValue.COMPLEX_UNIT_PX -> {
                    texSize.size / screenDensity
                }
                TypedValue.COMPLEX_UNIT_DIP -> {
                    texSize.size
                }
                TypedValue.COMPLEX_UNIT_SP -> {
                    (texSize.size * scaledDensity) / screenDensity
                }
                else -> {
                    texSize.size
                }
            }
        }

        private fun normalizeMetric(value: Float, fallback: Float, minimum: Float, maximum: Float): Float {
            return if (value.isFinite()) value.coerceIn(minimum, maximum) else fallback
        }
    }
}

/**
 * Set the default text size to a given unit and value.
 * @See [android.util.TypedValue] for the possible dimension units.
 *
 * @param unit The desired dimension unit.
 * @param size The desired size in the given units.
 */
data class MLSize(val size: Float, val unit: Int) {
    fun toPx(): Int {
        return when (unit) {
            TypedValue.COMPLEX_UNIT_PX -> {
                size.toInt()
            }
            TypedValue.COMPLEX_UNIT_DIP -> {
                (size * screenDensity).toInt()
            }
            TypedValue.COMPLEX_UNIT_SP -> {
                (size * scaledDensity).toInt()
            }
            else -> size.toInt()
        }
    }
}

enum class TexAlignment(val value: Int) {
    NATURAL(0),
    LEFT(1),
    RIGHT(2),
    CENTER(3),
    JUSTIFIED(4),
}
