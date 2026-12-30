//
//  CustomBaseView.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.plugin

import android.content.Context
import android.view.View
import android.util.TypedValue
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.utils.IView
import com.tsuijunxi.markline.native_.utils.LayoutSizedView
import com.tsuijunxi.markline.native_.utils.screenDensity
import java.lang.ref.WeakReference

abstract class CustomBaseView(var width: MLSize, var height: MLSize, var depth: MLSize) : IView, LayoutSizedView {
    private var left: Double = 0.0
    private var top: Double = 0.0
    protected var androidView: WeakReference<View>? = null

    override fun setLayoutSize(width: Double, height: Double, depth: Double) {
        this.width = MLSize(width.toFloat(), TypedValue.COMPLEX_UNIT_DIP)
        this.height = MLSize(height.toFloat(), TypedValue.COMPLEX_UNIT_DIP)
        this.depth = MLSize(depth.toFloat(), TypedValue.COMPLEX_UNIT_DIP)
    }

    abstract fun createAndroidView(context: Context): View

    override fun setX(x: Double) {
        left = x
        androidView?.get()?.translationX = left.toFloat() * screenDensity
    }

    override fun setY(y: Double) {
        top = y
        androidView?.get()?.translationY = top.toFloat() * screenDensity
    }

    override fun getViewWidth(): Double {
        return MarklineParam.getSize(width).toDouble()
    }

    override fun getViewHeight(): Double {
        return MarklineParam.getSize(height).toDouble()
    }

    override fun getViewDepth(): Double {
        return MarklineParam.getSize(depth).toDouble()
    }

    override fun getAndroidView(context: Context): View {
        var view = androidView?.get()
        if (view != null) {
            updateAndroidViewPosition()
            return view
        }
        view = createAndroidView(context)
        androidView = WeakReference(view)
        updateAndroidViewPosition()
        return view
    }

    override fun paintAndroidView(graphics2D: Graphics2D) {
        androidView?.get()?.visibility = View.VISIBLE
    }

    private fun updateAndroidViewPosition() {
        setX(left)
        setY(top)
    }

    internal val topPx: Float get() = top.toFloat() * screenDensity

    internal fun positionAndroidView(view: View) {
        view.translationX = left.toFloat() * screenDensity
        view.translationY = topPx
    }
}
