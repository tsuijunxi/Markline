package com.tsuijunxi.markline

import android.util.TypedValue
import android.content.res.Resources

/**
 * @Author: tsuijunxi
 * @Date:   2023/04/06
 */

fun Number.dp2px() : Int {
    return TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, this.toFloat(), Resources.getSystem().displayMetrics)
        .toInt()
}
fun Number.dp2pxf() : Float {
    return TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, this.toFloat(), Resources.getSystem().displayMetrics)
}