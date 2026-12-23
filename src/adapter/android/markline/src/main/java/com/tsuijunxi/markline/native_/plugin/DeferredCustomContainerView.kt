//
//  DeferredCustomContainerView.kt
//  Markline
//
//  Created by tsuijunxi on 12/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.plugin

import android.content.Context
import android.os.Looper
import android.util.TypedValue
import android.view.View
import androidx.annotation.Keep
import com.tsuijunxi.markline.api.*

/** Pure geometry can be set on the worker; native creation is deferred to main. */
internal class DeferredCustomContainerView(private val attributes: Map<String, String>, private val render: CustomContainerRender) :
    CustomBaseView(MLSize(0f, TypedValue.COMPLEX_UNIT_DIP), MLSize(0f, TypedValue.COMPLEX_UNIT_DIP), MLSize(0f, TypedValue.COMPLEX_UNIT_DIP)) {
    private var body = CustomMarkdownRect(0.0, 0.0, 0.0, 0.0)
    @Keep fun setContentRect(x: Double, y: Double, width: Double, height: Double) { body = CustomMarkdownRect(x, y, width, height) }
    override fun createAndroidView(context: Context): View {
        check(Looper.myLooper() == Looper.getMainLooper())
        return CustomContainerChromeView(context, body, render(context, attributes, getViewWidth(), getViewHeight(), body))
    }
}
