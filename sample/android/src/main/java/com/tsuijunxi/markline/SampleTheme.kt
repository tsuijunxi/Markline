//
//  SampleTheme.kt
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.content.Context
import android.content.res.Configuration
import com.tsuijunxi.markline.api.MarklineConfig

/** Demo-owned palette, captured before starting worker builds. The SDK receives concrete colors. */
internal data class SampleTheme(val dark: Boolean) {
    val background = if (dark) 0xff101114.toInt() else 0xfff4f5f7.toInt()
    val surface = if (dark) 0xff1c1e23.toInt() else 0xffffffff.toInt()
    val foreground = if (dark) 0xffe6edf3.toInt() else 0xff111827.toInt()
    val muted = if (dark) 0xffaab2be.toInt() else 0xff6b7280.toInt()
    val badgeText = if (dark) 0xff8de0ba.toInt() else 0xff14664f.toInt()
    val badgeBackground = if (dark) 0xff173f32.toInt() else 0xffdef5eb.toInt()

    fun style() = MarklineConfig.snapshot().let { base ->
        if (!dark) base else base.copy(
            tableBackgroundColor = surface, tableHeaderBackgroundColor = 0xff272b33.toInt(),
            tableBorderColor = 0xff414751.toInt(), quoteLeftRuleBackgroundColor = 0xff586170.toInt(),
            quoteForegroundColor = muted, linkForegroundColor = 0xff8bb4ff.toInt(),
            codeBackgroundColor = 0xff272b33.toInt(), strikeThroughColor = foreground, underlineColor = foreground,
            codePlainColor = foreground, codeKeywordColor = 0xffc4a5ff.toInt(), codeStringColor = 0xff8de0ba.toInt(),
            codeCommentColor = muted, codeNumberColor = 0xffffc48a.toInt(), codeOperatorColor = foreground,
            codeTypeColor = 0xff80d4f7.toInt(), codeFunctionColor = 0xffffa8c5.toInt(),
            codePropertyColor = 0xff8bb4ff.toInt(), codePreprocessorColor = 0xffe1a8ff.toInt(), codeLineNumberColor = muted)
    }
}

internal fun Context.sampleTheme() = SampleTheme(resources.configuration.uiMode and
    Configuration.UI_MODE_NIGHT_MASK == Configuration.UI_MODE_NIGHT_YES)
