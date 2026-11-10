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
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.native_.graphic.Graphics2D
import com.tsuijunxi.markline.native_.utils.IView
import com.tsuijunxi.markline.native_.utils.screenDensity
import java.lang.ref.WeakReference

abstract class CustomBaseView(var width: MLSize, var height: MLSize, var depth: MLSize) : IView {
    private var left: Double = 0.0
    private var top: Double = 0.0
    protected var androidView: WeakReference<View>? = null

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

    internal fun positionAndroidView(view: View) {
        view.translationX = left.toFloat() * screenDensity
        view.translationY = top.toFloat() * screenDensity
    }
}
