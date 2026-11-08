package com.tsuijunxi.markline.native_.graphic

import androidx.annotation.Keep

/**
 * @Author: tsuijunxi
 * @Date:   2023/04/06
 */

@Keep
enum class FontStyle(val value: Int) {
    Regular(0),
    Bold(1 shl 1),
    Italic(1 shl 2),
    BoldItalic(Bold.value or Italic.value)
}