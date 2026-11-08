package com.tsuijunxi.markline.native_.plugin

import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.utils.IView

/**
 * @Author: tsuijunxi
 * @Date:   2023/04/06
 */

@Keep
interface ICustomViewGenerator {
    fun createView(name: String, attribute: Map<String, String>): IView?

    fun layoutView(name: String, attribute: Map<String, String>): FloatArray

}
