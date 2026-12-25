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
import com.tsuijunxi.markline.api.*

internal fun inputCustomView() = CustomElementRegistration(CustomElementKey.tag("markline-input"), CustomElementProvider { request, _ ->
    PreparedCustomElement.hosted(CustomElementSize(130.0, 16.0)) { context, _, _ ->
        EditText(context).apply {
            textSize = 12F
            setText(request.attributes["base"].orEmpty())
            setBackgroundColor(Color.YELLOW)
            setPadding(0, 0, 0, 0)
        }
    }
})
