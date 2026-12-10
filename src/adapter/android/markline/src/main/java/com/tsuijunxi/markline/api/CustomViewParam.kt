//
//  CustomViewParam.kt
//  Markline
//
//  Created by tsuijunxi on 11/17/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import android.content.Context
import android.os.Looper
import android.util.TypedValue
import android.view.View
import com.tsuijunxi.markline.native_.plugin.CustomBaseView
import com.tsuijunxi.markline.native_.plugin.ICustomViewGenerator
import com.tsuijunxi.markline.native_.plugin.IConstrainedCustomViewGenerator
import com.tsuijunxi.markline.native_.utils.IView
import java.util.Collections

/**
 * Attachment dimensions in logical dp, relative to its internal text baseline.
 * @property width Horizontal space reserved by layout.
 * @property height Space above the baseline.
 * @property depth Space below the baseline; height + depth is the total height.
 */
data class CustomViewSize(val width: Double, val height: Double, val depth: Double = 0.0)

/** Build-thread measurement; do not create or mutate Android Views in this callback. */
typealias CustomViewLayout = (Map<String, String>) -> CustomViewSize

/** Main-thread factory; dimensions are the normalized layout width, height and depth in dp. */
typealias CustomViewRender = (Context, Map<String, String>, Double, Double, Double) -> View

/**
 * Paired measurement and native-view callbacks for a custom HTML tag.
 * Supply through MarklineParam.customViews so width/style rebuilds retain the callbacks.
 * Callbacks can be retained by documents and streams; avoid capturing an Activity unnecessarily.
 * @property layoutFunc Runs on the calling build thread, including streaming and background rebuilds.
 * Independent builds may invoke the same callback concurrently; keep captured state thread-safe.
 * @property renderFunc Creates an unattached View on main when the attachment is first displayed.
 * It receives the dimensions already chosen by layout, so do not measure the attachment again.
 */
class CustomViewParam(val layoutFunc: CustomViewLayout, val renderFunc: CustomViewRender) {
    var measureFunc: CustomViewMeasure? = null
        private set

    companion object {
        /** Width-dependent measurement on the build thread; View creation remains on main. */
        @JvmStatic
        fun measured(measureFunc: CustomViewMeasure, renderFunc: CustomViewRender): CustomViewParam =
            CustomViewParam({ CustomViewSize(0.0, 0.0) }, renderFunc).also { it.measureFunc = measureFunc }
    }

    internal fun asGenerator(): ICustomViewGenerator {
        val legacy = object : ICustomViewGenerator {
            override fun layoutView(name: String, attribute: Map<String, String>): FloatArray {
                val size = layoutFunc(snapshot(attribute))
                return floatArrayOf(size.width.toFloat(), size.height.toFloat(), size.depth.toFloat())
            }
            override fun createView(name: String, attribute: Map<String, String>): IView {
                val attributes = snapshot(attribute)
                return DeferredCustomView(attributes.getValue("width").toDouble(), attributes.getValue("height").toDouble(),
                    attributes.getValue("depth").toDouble(), attributes, renderFunc)
            }
        }
        if (measureFunc == null) return legacy
        return object : IConstrainedCustomViewGenerator, ICustomViewGenerator by legacy {
            override fun measureView(name: String, attribute: Map<String, String>, context: CustomViewMeasureContext): FloatArray {
                val size = requireNotNull(measureFunc)(snapshot(attribute), context)
                return floatArrayOf(size.width.toFloat(), size.height.toFloat(), size.depth.toFloat())
            }
        }
    }

    private fun snapshot(attributes: Map<String, String>): Map<String, String> =
        Collections.unmodifiableMap(LinkedHashMap(attributes))
}

/** Internal wrapper: constructing it is safe on a worker; accessing its View requires main. */
internal class DeferredCustomView(
    width: Double,
    height: Double,
    depth: Double,
    private val attributes: Map<String, String>,
    private val render: CustomViewRender
) : CustomBaseView(
    MLSize(width.toFloat(), TypedValue.COMPLEX_UNIT_DIP),
    MLSize(height.toFloat(), TypedValue.COMPLEX_UNIT_DIP),
    MLSize(depth.toFloat(), TypedValue.COMPLEX_UNIT_DIP)
) {
    override fun getAndroidView(context: Context): View {
        check(Looper.myLooper() == Looper.getMainLooper()) { "Custom attachment Views must be accessed on the main thread" }
        return super.getAndroidView(context)
    }

    override fun createAndroidView(context: Context): View {
        check(Looper.myLooper() == Looper.getMainLooper()) { "Custom attachment Views must be created on the main thread" }
        val resolvedAttributes = LinkedHashMap(attributes)
        resolvedAttributes["width"] = getViewWidth().toString()
        resolvedAttributes["height"] = getViewHeight().toString()
        resolvedAttributes["depth"] = getViewDepth().toString()
        return render(context, Collections.unmodifiableMap(resolvedAttributes), getViewWidth(), getViewHeight(), getViewDepth())
    }
}
