//
//  InputCustomView.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.graphics.Color
import android.widget.EditText
import com.tsuijunxi.markline.api.CustomViewParam
import com.tsuijunxi.markline.api.CustomViewSize

internal fun inputCustomView() = CustomViewParam(
    layoutFunc = { CustomViewSize(130.0, 16.0) },
    renderFunc = { context, _, _, _, _ ->
        EditText(context).apply {
            textSize = 12F
            setBackgroundColor(Color.YELLOW)
            setPadding(0, 0, 0, 0)
        }
    }
)
