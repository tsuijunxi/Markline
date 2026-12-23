//
//  DeferredCustomView.kt
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.plugin

import android.content.Context
import android.os.Looper
import android.util.TypedValue
import android.view.View
import com.tsuijunxi.markline.api.CustomViewRender
import com.tsuijunxi.markline.api.MLSize
import java.util.Collections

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
    /** Reuse only an unchanged factory input; duplicate attachments are matched once per paint. */
    internal fun matches(other: DeferredCustomView): Boolean =
        render === other.render && attributes == other.attributes &&
            getViewWidth() == other.getViewWidth() && getViewHeight() == other.getViewHeight() &&
            getViewDepth() == other.getViewDepth()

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
