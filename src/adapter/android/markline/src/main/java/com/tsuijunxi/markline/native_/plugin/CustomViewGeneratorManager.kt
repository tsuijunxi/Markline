//
//  CustomViewGeneratorManager.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.plugin

import com.tsuijunxi.markline.api.CustomViewParam
import com.tsuijunxi.markline.api.CustomViewMeasureContext
import androidx.annotation.Keep
import com.tsuijunxi.markline.native_.utils.IView
import java.util.*
import java.io.Closeable
import java.util.concurrent.ConcurrentHashMap



open class CustomViewGeneratorManager(customViews: Map<String, CustomViewParam> = emptyMap()) : ICustomViewGenerator, Closeable {

    private val creatorMap = ConcurrentHashMap<String, ICustomViewGenerator>()
    private val customViewList = LinkedList<IView>()

    public fun getCustomViewList() : LinkedList<IView> {
        return customViewList
    }

    @Synchronized fun beginBuild() {
        customViewList.clear()
    }

    @Synchronized fun registerViewGenerator(name: String, generator: ICustomViewGenerator) {
        check(nPtr != 0L) { "CustomViewGeneratorManager is closed" }
        val normalizedName = name.trim().toLowerCase(Locale.ROOT)
        require(CUSTOM_TAG_NAME.matches(normalizedName)) { "Invalid custom HTML tag name: $name" }
        creatorMap[normalizedName] = generator
        nRegister(normalizedName, nPtr)
    }

    var nPtr : Long = 0L

    init {
        customViews.keys.forEach { name ->
            val normalized = name.trim().toLowerCase(Locale.ROOT)
            require(CUSTOM_TAG_NAME.matches(normalized) && normalized != "img") { "Invalid custom HTML tag name: $name" }
        }
        nPtr = nCreate(this)
        try {
            registerViewGenerator("img", CustomImageViewGenerator())
            customViews.forEach { (name, callbacks) -> registerViewGenerator(name, callbacks.asGenerator()) }
        } catch (error: Throwable) {
            close()
            throw error
        }
    }

    fun interceptTag(name: String): Boolean {
        return creatorMap.containsKey(name)
    }

    override fun createView(name: String, attribute: Map<String, String>): IView? {
        val generator = creatorMap[name] ?: return null
        var view = generator.createView(name, attribute)
        view?.let { customViewList.add(view) }
        return view
    }

    override fun layoutView(name: String, attribute: Map<String, String>): FloatArray {
        val generator = creatorMap[name] ?: return FloatArray(3)
        return generator.layoutView(name, attribute)
    }

    @Keep fun supportsConstrainedMeasurement(name: String): Boolean = creatorMap[name] is IConstrainedCustomViewGenerator

    @Keep fun measureView(name: String, attribute: Map<String, String>, constraints: DoubleArray, fontName: String, fontStyle: Int): FloatArray {
        require(constraints.size == 5)
        val generator = creatorMap[name] ?: return FloatArray(3)
        val context = CustomViewMeasureContext(constraints[0], constraints[1], constraints[2], constraints[3], fontName, constraints[4], fontStyle)
        return if (generator is IConstrainedCustomViewGenerator) generator.measureView(name, attribute, context)
            else generator.layoutView(name, attribute)
    }

    @Synchronized override fun close() {
        if (nPtr == 0L) return;
        nFinalize(nPtr)
        nPtr = 0L
    }


    private external fun nCreate(customViewGenerator: ICustomViewGenerator): Long
    private external fun nFinalize(ptr: Long)
    private external fun nRegister(name: String, ptr: Long)

    private companion object {
        val CUSTOM_TAG_NAME = Regex("[a-z][a-z0-9_-]*")
    }
}
