package com.tsuijunxi.markline.native_.utils

import android.content.Context
import android.view.View
import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.graphic.Graphics2D

/**
 * @Author: tsuijunxi
 * @Date:   2023/04/06
 */

@Keep
interface IView {

    fun setX(x: Double)

    fun setY(y: Double)

    fun getViewWidth(): Double

    fun getViewHeight(): Double

    fun getViewDepth(): Double

    fun getAndroidView(context: Context): View

    fun paintAndroidView(graphics2D: Graphics2D)
}