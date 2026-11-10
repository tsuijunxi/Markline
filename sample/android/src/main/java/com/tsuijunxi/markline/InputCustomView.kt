//
//  InputCustomView.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.content.Context
import android.graphics.Color
import android.view.View
import android.widget.EditText
import android.widget.LinearLayout
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.native_.plugin.CustomBaseView
import com.tsuijunxi.markline.native_.utils.screenWidth

class InputCustomView(width: MLSize, height: MLSize, depth: MLSize) : CustomBaseView(width, height, depth) {
    override fun createAndroidView(context: Context): View {
        var editView = EditText(context)
        editView.textSize = 12F
        editView.setBackgroundColor(Color.YELLOW)
        editView.setPadding(0,0,0,0)
        return editView
    }
}
