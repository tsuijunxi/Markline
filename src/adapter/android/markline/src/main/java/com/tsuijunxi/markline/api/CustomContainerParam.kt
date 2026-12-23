//
//  CustomContainerParam.kt
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import androidx.annotation.Keep
import android.content.Context
import android.view.View
import com.tsuijunxi.markline.native_.plugin.DeferredCustomContainerView
import com.tsuijunxi.markline.native_.plugin.ICustomViewGenerator
import com.tsuijunxi.markline.native_.utils.IView

/** Region identity and business-supplied source. Offsets inside this source are local UTF-8 bytes. */
data class CustomMarkdownContent(val identifier: String, val source: String) {
    init { require(identifier.isNotEmpty()) }
}

data class CustomMarkdownRect(val x: Double, val y: Double, val width: Double, val height: Double)

/** Business placement of the measured Markdown region and total card height, in logical dp. */
data class CustomContainerLayout(val markdownRect: CustomMarkdownRect, val height: Double)

/** Build-thread measurement. The context expires as soon as the layout callback returns. */
@Keep
class CustomContainerLayoutContext internal constructor(private var handle: Long, val maximumWidth: Double) {
    private val owner = Thread.currentThread()
    fun measureMarkdown(width: Double): CustomViewSize {
        check(handle != 0L && owner === Thread.currentThread()) { "Container layout context expired or used on another thread" }
        return CustomViewSize(width, nMeasure(handle, width))
    }
    internal fun expire() { handle = 0L }
    private external fun nMeasure(handle: Long, width: Double): Double
}

typealias CustomContainerContent = (Map<String, String>, String) -> CustomMarkdownContent
typealias CustomContainerMeasure = (Map<String, String>, CustomContainerLayoutContext) -> CustomContainerLayout
typealias CustomContainerRender = (Context, Map<String, String>, Double, Double, CustomMarkdownRect) -> View

/**
 * Business owns its opaque HTML body: extract <markdown> in contentFunc, measure the body in
 * layoutFunc, then return its rectangle and card height. These two callbacks run on the build
 * thread; renderFunc runs on main. The body is a child of the SAME document, with unified selection.
 * First version declares one Markdown region per card. Do not create an inner MarklineView.
 */
class CustomContainerParam(val contentFunc: CustomContainerContent, val containerLayout: CustomContainerMeasure,
    val containerRender: CustomContainerRender) : CustomViewParam({ CustomViewSize(0.0, 0.0) }, { _, _, _, _, _ -> error("Container factory required") }) {
    internal fun asContainerGenerator(): ICustomViewGenerator = object : ICustomViewGenerator {
        override fun layoutView(name: String, attribute: Map<String, String>) = FloatArray(3)
        override fun createView(name: String, attribute: Map<String, String>): IView = DeferredCustomContainerView(attribute.toMap(), containerRender)
    }
}
