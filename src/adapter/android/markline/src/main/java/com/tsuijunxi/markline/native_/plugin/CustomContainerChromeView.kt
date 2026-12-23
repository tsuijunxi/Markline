//
//  CustomContainerChromeView.kt
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.plugin

import android.content.Context
import android.graphics.Canvas
import android.graphics.Path
import android.view.MotionEvent
import android.view.View
import android.widget.FrameLayout
import com.tsuijunxi.markline.api.CustomMarkdownRect

/** The document owns drawing/hit testing inside its content slot. */
internal class CustomContainerChromeView(context: Context, private val body: CustomMarkdownRect, child: View) : FrameLayout(context) {
    private val density = resources.displayMetrics.density
    private val mask = Path()
    init { addView(child, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT)) }

    override fun onSizeChanged(width: Int, height: Int, oldWidth: Int, oldHeight: Int) {
        super.onSizeChanged(width, height, oldWidth, oldHeight)
        mask.reset()
        mask.fillType = Path.FillType.EVEN_ODD
        mask.addRect(0f, 0f, width.toFloat(), height.toFloat(), Path.Direction.CW)
        mask.addRect((body.x * density).toFloat(), (body.y * density).toFloat(),
            ((body.x + body.width) * density).toFloat(), ((body.y + body.height) * density).toFloat(), Path.Direction.CW)
    }

    override fun dispatchDraw(canvas: Canvas) {
        val checkpoint = canvas.save()
        canvas.clipPath(mask)
        super.dispatchDraw(canvas)
        canvas.restoreToCount(checkpoint)
    }

    override fun dispatchTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_DOWN && event.x >= body.x * density &&
            event.x < (body.x + body.width) * density && event.y >= body.y * density && event.y < (body.y + body.height) * density) return false
        return super.dispatchTouchEvent(event)
    }
}
