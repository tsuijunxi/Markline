package com.tsuijunxi.markline.api
import androidx.annotation.Keep

/**
 * @Author: tsuijunxi
 * @Date:   2023/06/19
 */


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
            underlineColor = color("underlineColor")
        )
    }

    private external fun nSnapshot(): Map<String, Any>

    fun setTableBorderColor(c : Int) {
        nSetTableBorderColor(c)
    }

    fun setTableBorderWidth(tableBorderWidth : Float) {
        nSetTableBorderWidth(tableBorderWidth)
    }

    fun setTableCellInsets(top : Int, left : Int, bottom: Int, right : Int) {
        nSetTableCellInsets(top, left, bottom, right)
    }


    fun setQuoteLeftRuleWidth(quoteLeftRuleWidth : Float) {
        nSetQuoteLeftRuleWidth(quoteLeftRuleWidth)
    }

    fun setQuoteLeftRuleBackgroundColor(c : Int) {
        nSetQuoteLeftRuleBackgroundColor(c)
    }

    fun setQuoteForegroundColor(c : Int) {
        nSetQuoteForegroundColor(c)
    }

    fun setQuoteContentInsets(top : Int, left : Int, bottom: Int, right : Int) {
        nSetQuoteContentInsets(top, left, bottom, right)
    }

    fun setLinkForegroundColor(c : Int) {
        nSetLinkForegroundColor(c)
    }

    fun setCodeBackgroundColor(c : Int) {
        nSetCodeBackgroundColor(c)
    }

    fun setCodeContentInsets(top : Int, left : Int, bottom: Int, right : Int) {
        nSetCodeContentInsets(top, left, bottom, right)
    }

    fun setShowsCodeBlockLineNumbers(showsLineNumbers: Boolean) {
        nSetShowsCodeBlockLineNumbers(showsLineNumbers)
    }

    fun setListLeftPadding(listLeftPadding: Float) {
        nSetListLeftPadding(listLeftPadding)
    }

    fun setStrikeThroughBorderWidth(strikeThroughBorderWidth: Float) {
        nSetStrikeThroughBorderWidth(strikeThroughBorderWidth)
    }

    fun setStrikeThroughColor(c: Int) {
        nSetStrikeThroughColor(c)
    }

    fun setUnderlineBorderWidth(underlineBorderWidth : Float) {
        nSetUnderlineBorderWidth(underlineBorderWidth)
    }

    fun setUnderlineBottomPaddingFactor(underlineBottomPaddingFactor : Float) {
        nSetUnderlineBottomPaddingFactor(underlineBottomPaddingFactor)
    }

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
data class MarklineInsets(@JvmField val top: Double = 0.0, @JvmField val left: Double = 0.0, @JvmField val bottom: Double = 0.0, @JvmField val right: Double = 0.0)

/** Independent block styles. Use MarklineConfig.snapshot() to capture global defaults. */
@Keep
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
    @JvmField val wrapsCodeBlockLines: Boolean = false
)

