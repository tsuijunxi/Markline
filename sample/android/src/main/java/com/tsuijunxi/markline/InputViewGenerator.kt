//
//  InputViewGenerator.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.util.TypedValue
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.native_.plugin.ICustomViewGenerator
import com.tsuijunxi.markline.native_.utils.IView

class InputViewGenerator : ICustomViewGenerator {
    override fun createView(name: String, attribute: Map<String, String>): IView? {
        val width = MLSize(130F, TypedValue.COMPLEX_UNIT_DIP)
        val height = MLSize(16F, TypedValue.COMPLEX_UNIT_DIP)
        val depth = MLSize(-5F, TypedValue.COMPLEX_UNIT_DIP)
        return InputCustomView(width, height, depth)
    }

    override fun layoutView(name: String, attribute: Map<String, String>): FloatArray {
        var fa = arrayOf(130F, 16F, -5F)
        return fa.toFloatArray()
    }
}
