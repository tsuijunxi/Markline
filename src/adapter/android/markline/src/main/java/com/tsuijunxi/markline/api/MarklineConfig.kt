//
//  MarklineConfig.kt
//  Markline
//
//  Created by tsuijunxi on 2026/06/19.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api
import androidx.annotation.Keep


/** Global defaults for new builds. Initialize first; use MarklineStyle for request-local changes. */
@Keep
object MarklineConfig {

    /** Captures one atomic native configuration snapshot; initialize Markline first. */
    fun snapshot(): MarklineStyle {
        MarklineEngine.requireInitialized()
        val values = nSnapshot()
        fun number(key: String) = (values.getValue(key) as Number).toDouble()

        fun color(key: String) = (values.getValue(key) as Number).toInt()

        fun insets(key: String) = MarklineInsets(number(key + "Top"), number(key + "Left"), number(key + "Bottom"), number(key + "Right"))
        return MarklineStyle(
            tableBorderWidth = number("tableBorderWidth"),
            tableBorderColor = color("tableBorderColor"),
            tableCellInsets = insets("tableCellInsets"),
            quoteLeftRuleWidth = number("quoteLeftRuleWidth"),
            quoteLeftRuleBackgroundColor = color("quoteLeftRuleBackgroundColor"),
            quoteContentInsets = insets("quoteContentInsets"),
            quoteForegroundColor = color("quoteForegroundColor"),
            linkForegroundColor = color("linkForegroundColor"),
            codeBackgroundColor = color("codeBackgroundColor"),
            codeContentInsets = insets("codeContentInsets"),
            showsCodeBlockLineNumbers = values.getValue("showsCodeBlockLineNumbers") as Boolean,
            showsCodeBlockLanguage = values.getValue("showsCodeBlockLanguage") as Boolean,
            showsCodeBlockCopyButton = values.getValue("showsCodeBlockCopyButton") as Boolean,
            wrapsCodeBlockLines = values.getValue("wrapsCodeBlockLines") as Boolean,
            listLeftPadding = number("listLeftPadding"),
            strikeThroughBorderWidth = number("strikeThroughBorderWidth"),
            strikeThroughColor = color("strikeThroughColor"),
            underlineBorderWidth = number("underlineBorderWidth"),
            underlineBottomPaddingFactor = number("underlineBottomPaddingFactor"),
            underlineColor = color("underlineColor"),
            codePlainColor = color("codePlainColor"),
            codeKeywordColor = color("codeKeywordColor"),
            codeStringColor = color("codeStringColor"),
            codeCommentColor = color("codeCommentColor"),
            codeNumberColor = color("codeNumberColor"),
            codeOperatorColor = color("codeOperatorColor"),
            codeTypeColor = color("codeTypeColor"),
            codeFunctionColor = color("codeFunctionColor"),
            codePropertyColor = color("codePropertyColor"),
            codePreprocessorColor = color("codePreprocessorColor"),
            codeLineNumberColor = color("codeLineNumberColor"),
            tableBackgroundColor = color("tableBackgroundColor"),
            tableHeaderBackgroundColor = color("tableHeaderBackgroundColor")
        )
    }

    private external fun nSnapshot(): Map<String, Any>

    /** Changes the global default. Table cell border color. */
    fun setTableBorderColor(c : Int) {
        nSetTableBorderColor(c)
    }

    /** Changes the global default. Table cell border thickness in logical dp units. */
    fun setTableBorderWidth(tableBorderWidth : Float) {
        nSetTableBorderWidth(tableBorderWidth)
    }

    /** Changes the global default. Padding inside each table cell, in logical dp units. */
    fun setTableCellInsets(top : Int, left : Int, bottom: Int, right : Int) {
        nSetTableCellInsets(top, left, bottom, right)
    }


    /** Changes the global default. Quote rule thickness, deducted from the child layout width. */
    fun setQuoteLeftRuleWidth(quoteLeftRuleWidth : Float) {
        nSetQuoteLeftRuleWidth(quoteLeftRuleWidth)
    }

    /** Changes the global default. Quote rule color. */
    fun setQuoteLeftRuleBackgroundColor(c : Int) {
        nSetQuoteLeftRuleBackgroundColor(c)
    }

    /** Changes the global default. Inherited text color inside quoted content. */
    fun setQuoteForegroundColor(c : Int) {
        nSetQuoteForegroundColor(c)
    }

    /** Changes the global default. Padding between the quote rule/container and its children, in logical dp units. */
    fun setQuoteContentInsets(top : Int, left : Int, bottom: Int, right : Int) {
        nSetQuoteContentInsets(top, left, bottom, right)
    }

    /** Changes the global default. Text color for links. */
    fun setLinkForegroundColor(c : Int) {
        nSetLinkForegroundColor(c)
    }

    /** Changes the global default. Background color for inline code and code blocks. */
    fun setCodeBackgroundColor(c : Int) {
        nSetCodeBackgroundColor(c)
    }

    /** Changes the global default. Code content padding in logical dp units; included in measurement. */
    fun setCodeContentInsets(top : Int, left : Int, bottom: Int, right : Int) {
        nSetCodeContentInsets(top, left, bottom, right)
    }

    /** Changes the global default. Whether code blocks reserve and display a fixed line-number column. */
    fun setShowsCodeBlockLineNumbers(showsLineNumbers: Boolean) {
        nSetShowsCodeBlockLineNumbers(showsLineNumbers)
    }

    /** Changes the global default. Additional gap between a list marker and its content, in logical dp units. */
    fun setListLeftPadding(listLeftPadding: Float) {
        nSetListLeftPadding(listLeftPadding)
    }

    /** Changes the global default. Strikethrough thickness in logical dp units. */
    fun setStrikeThroughBorderWidth(strikeThroughBorderWidth: Float) {
        nSetStrikeThroughBorderWidth(strikeThroughBorderWidth)
    }

    /** Changes the global default. Strikethrough color. */
    fun setStrikeThroughColor(c: Int) {
        nSetStrikeThroughColor(c)
    }

    /** Changes the global default. Underline thickness in logical dp units. */
    fun setUnderlineBorderWidth(underlineBorderWidth : Float) {
        nSetUnderlineBorderWidth(underlineBorderWidth)
    }

    /** Changes the global default. Multiplier controlling underline offset below the text baseline. */
    fun setUnderlineBottomPaddingFactor(underlineBottomPaddingFactor : Float) {
        nSetUnderlineBottomPaddingFactor(underlineBottomPaddingFactor)
    }

    /** Changes the global default. Underline color. */
    fun setUnderlineColor(c : Int) {
        nSetUnderlineColor(c)
    }

    private external fun nSetTableBorderColor(c : Int)

    private external fun nSetTableBorderWidth(width : Float)

    private external fun nSetTableCellInsets(top : Int, left : Int, bottom : Int, right : Int)

    private external fun nSetQuoteLeftRuleBackgroundColor(c : Int)

    private external fun nSetQuoteLeftRuleWidth(width : Float)

    private external fun nSetQuoteForegroundColor(c : Int)

    private external fun nSetQuoteContentInsets(top : Int, left : Int, bottom : Int, right : Int)

    private external fun nSetLinkForegroundColor(c : Int)

    private external fun nSetCodeBackgroundColor(c : Int)

    private external fun nSetCodeContentInsets(top : Int, left : Int, bottom : Int, right : Int)

    private external fun nSetShowsCodeBlockLineNumbers(showsLineNumbers: Boolean)

    private external fun nSetListLeftPadding(listLeftPadding: Float)

    private external fun nSetStrikeThroughBorderWidth(strikeThroughBorderWidth: Float)

    private external fun nSetStrikeThroughColor(c: Int)

    private external fun nSetUnderlineBorderWidth(underlineBorderWidth : Float)

    private external fun nSetUnderlineBottomPaddingFactor(underlineBottomPaddingFactor : Float)

    private external fun nSetUnderlineColor(c : Int)
}

/** Insets in logical layout units; immutable so copies cannot share mutable geometry. */
@Keep
/**
 * Padding in logical document units (dp).
 * @property top Space above content.
 * @property left Space to the left of content.
 * @property bottom Space below content.
 * @property right Space to the right of content.
 */
data class MarklineInsets(@JvmField val top: Double = 0.0, @JvmField val left: Double = 0.0, @JvmField val bottom: Double = 0.0, @JvmField val right: Double = 0.0)

/** Independent block styles. Use MarklineConfig.snapshot() to capture global defaults. */
@Keep
/**
 * Immutable per-request block style; use copy to change an existing configuration.
 * @property tableBorderWidth Table cell border thickness in logical dp units.
 * @property tableBorderColor Table cell border color.
 * @property tableCellInsets Padding inside each table cell, in logical dp units.
 * @property quoteLeftRuleWidth Quote rule thickness, deducted from the child layout width.
 * @property quoteLeftRuleBackgroundColor Quote rule color.
 * @property quoteContentInsets Padding between the quote rule/container and its children, in logical dp units.
 * @property quoteForegroundColor Inherited text color inside quoted content.
 * @property linkForegroundColor Text color for links.
 * @property codeBackgroundColor Background color for inline code and code blocks.
 * @property codeContentInsets Code content padding in logical dp units; included in measurement.
 * @property showsCodeBlockLineNumbers Whether code blocks reserve and display a fixed line-number column.
 * @property showsCodeBlockLanguage Whether code blocks show the language label in a measured header.
 * @property showsCodeBlockCopyButton Whether code blocks show a whole-code copy button in the header.
 * @property listLeftPadding Additional gap between a list marker and its content, in logical dp units.
 * @property strikeThroughBorderWidth Strikethrough thickness in logical dp units.
 * @property strikeThroughColor Strikethrough color.
 * @property underlineBorderWidth Underline thickness in logical dp units.
 * @property underlineBottomPaddingFactor Multiplier controlling underline offset below the text baseline.
 * @property underlineColor Underline color.
 * @property wrapsCodeBlockLines Enables display wrapping without changing code text or logical line numbers.
 */
data class MarklineStyle(
    @JvmField val tableBorderWidth: Double = 1.0,
    @JvmField val tableBorderColor: Int = 0xffdfe2e5.toInt(),
    @JvmField val tableCellInsets: MarklineInsets = MarklineInsets(5.0, 8.0, 5.0, 8.0),
    @JvmField val quoteLeftRuleWidth: Double = 4.0,
    @JvmField val quoteLeftRuleBackgroundColor: Int = 0xffdfe2e5.toInt(),
    @JvmField val quoteContentInsets: MarklineInsets = MarklineInsets(4.0, 8.0, 4.0, 0.0),
    @JvmField val quoteForegroundColor: Int = 0xff999999.toInt(),
    @JvmField val linkForegroundColor: Int = 0xff3f5cd4.toInt(),
    @JvmField val codeBackgroundColor: Int = 0xffdfe2e5.toInt(),
    @JvmField val codeContentInsets: MarklineInsets = MarklineInsets(0.0, 0.0, 0.0, 0.0),
    @JvmField val showsCodeBlockLineNumbers: Boolean = true,
    @JvmField val listLeftPadding: Double = 0.0,
    @JvmField val strikeThroughBorderWidth: Double = 1.0,
    @JvmField val strikeThroughColor: Int = 0xff000000.toInt(),
    @JvmField val underlineBorderWidth: Double = 1.0,
    @JvmField val underlineBottomPaddingFactor: Double = 1.0,
    @JvmField val underlineColor: Int = 0xff000000.toInt(),
    @JvmField val showsCodeBlockLanguage: Boolean = false,
    @JvmField val showsCodeBlockCopyButton: Boolean = false,
    @JvmField val wrapsCodeBlockLines: Boolean = false,
    /** Host-supplied code colors; defaults preserve the existing syntax palette. */
    @JvmField val codePlainColor: Int = 0xff111827.toInt(),
    @JvmField val codeKeywordColor: Int = 0xff7c3aed.toInt(),
    @JvmField val codeStringColor: Int = 0xff0f766e.toInt(),
    @JvmField val codeCommentColor: Int = 0xff6b7280.toInt(),
    @JvmField val codeNumberColor: Int = 0xffb45309.toInt(),
    @JvmField val codeOperatorColor: Int = 0xff374151.toInt(),
    @JvmField val codeTypeColor: Int = 0xff0369a1.toInt(),
    @JvmField val codeFunctionColor: Int = 0xff9f1239.toInt(),
    @JvmField val codePropertyColor: Int = 0xff1d4ed8.toInt(),
    @JvmField val codePreprocessorColor: Int = 0xffa21caf.toInt(),
    @JvmField val codeLineNumberColor: Int = 0xff8b949e.toInt(),
    /** Table fills as packed ARGB. Table text inherits the document foreground. */
    @JvmField val tableBackgroundColor: Int = 0xffffffff.toInt(),
    @JvmField val tableHeaderBackgroundColor: Int = 0xfff3f4f6.toInt()
)

