//
//  FontStyle.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import androidx.annotation.Keep

@Keep
enum class FontStyle(val value: Int) {
    Regular(0),
    Bold(1 shl 1),
    Italic(1 shl 2),
    BoldItalic(Bold.value or Italic.value)
}
