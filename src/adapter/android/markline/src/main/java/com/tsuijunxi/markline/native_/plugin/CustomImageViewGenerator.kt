//
//  CustomImageViewGenerator.kt
//  Markline
//
//  Created by tsuijunxi on 2026/05/11.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.plugin

import android.util.TypedValue
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.native_.utils.IView

internal class CustomImageViewGenerator() : ICustomViewGenerator {
    override fun createView(name: String, attribute: Map<String, String>): IView? {
        return CustomImageView(
            MLSize(attribute["width"].toString().toFloat(), TypedValue.COMPLEX_UNIT_DIP),
            MLSize(attribute["height"].toString().toFloat(), TypedValue.COMPLEX_UNIT_DIP),
            MLSize(attribute["depth"].toString().toFloat(), TypedValue.COMPLEX_UNIT_DIP),
            attribute["src"].orEmpty(), attribute["alt"].orEmpty()
        )
    }

    override fun layoutView(name: String, attribute: Map<String, String>): FloatArray {
        var fa = arrayOf(attribute["width"].toString().toFloat(), attribute["height"].toString().toFloat(), attribute["depth"].toString().toFloat())
        return fa.toFloatArray()
    }
}
