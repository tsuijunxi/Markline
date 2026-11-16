//
//  MarklineParam.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.graphics.Color
import android.util.TypedValue
import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.graphic.FontStyle
import com.tsuijunxi.markline.native_.utils.scaledDensity
import com.tsuijunxi.markline.native_.utils.screenDensity
import java.util.Collections

/**
 * Build input; do not mutate shared state while an associated request is running.
 * @property content Original Markdown source.
 * @property maxWidth Available width with an explicit unit; layout converts it to logical dp.
 * @property fontSize Base text size with an explicit unit; SP respects the installed font scale.
 * @property fontName Requested family, with fallback for missing characters; defaults to sans.
 * @property fontStyle FontStyle bit mask applied to base text.
 * @property lineHeightMultiple Extra line-height ratio: requested height is font size * (1 + ratio).
 * @property alignment Paragraph alignment; NATURAL follows the paragraph base direction.
 * @property foregroundColor Base text color as packed ARGB.
 * @property backgroundColor Document background as packed ARGB; transparent by default.
 * @property enableSemanticContentRightToLeft Requests an RTL base direction and container defaults.
 * @property layoutStyle Immutable request-local style; null captures global defaults during construction.
 * @property customViews Tag-to-callback definitions captured for ordinary builds, streaming and relayout.
 * The map is copied; measurement runs on the build thread and native Views are created on main.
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
    val layoutStyle: MarklineStyle? = null,
    customViews: Map<String, CustomViewParam> = emptyMap()
) {
    /** Immutable snapshot of custom attachment callbacks, retained by parameter copies. */
    val customViews: Map<String, CustomViewParam> = Collections.unmodifiableMap(LinkedHashMap(customViews))

    // Internal UTF-8 boundary carried only by streaming-document rebuilds.
    internal var presentationSourceEnd: Long = -1L

    protected var texWidth: Int = normalizeMetric(getSize(maxWidth), 1f, 1f, 32768f).toInt()
    protected var textSize: Float = normalizeMetric(getSize(fontSize), 14f, 1f, 512f)
    protected var alignValue: Int = alignment.value

    /** Returns a parameter copy with a new width, preserving any streaming presentation boundary. */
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
        layoutStyle = layoutStyle,
        customViews = customViews
    ).also { it.presentationSourceEnd = presentationSourceEnd }

    /** Returns a parameter copy with new source; clears the old source's presentation boundary. */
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
        layoutStyle = layoutStyle,
        customViews = customViews
    )

    /** Returns a parameter copy with this immutable style and the same source/display boundary. */
    open fun withLayoutStyle(style: MarklineStyle): MarklineParam = MarklineParam(
        content, maxWidth, fontSize, fontName, fontStyle, lineHeightMultiple, alignment,
        foregroundColor, backgroundColor, enableSemanticContentRightToLeft, style, customViews
    ).also { it.presentationSourceEnd = presentationSourceEnd }

    /** Appearance requests retain the bound document's attachment factories. */
    internal fun withCustomViews(value: Map<String, CustomViewParam>): MarklineParam = MarklineParam(
        content, maxWidth, fontSize, fontName, fontStyle, lineHeightMultiple, alignment,
        foregroundColor, backgroundColor, enableSemanticContentRightToLeft, layoutStyle, value
    ).also { it.presentationSourceEnd = presentationSourceEnd }

    /** Returns normalized layout width in logical dp units, clamped to the engine's supported range. */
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
 * A dimension with explicit units, used for width and font size.
 * @property size Magnitude before unit conversion.
 * @property unit TypedValue.COMPLEX_UNIT_PX, COMPLEX_UNIT_DIP or COMPLEX_UNIT_SP.
 */
data class MLSize(val size: Float, val unit: Int) {
    /** Converts this size to physical pixels using the installed display metrics; truncates to Int. */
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

/**
 * Paragraph alignment. Justified spacing expansion is currently limited.
 * @property value Native enum code.
 */
enum class TexAlignment(val value: Int) {
    NATURAL(0),
    LEFT(1),
    RIGHT(2),
    CENTER(3),
    JUSTIFIED(4),
}
