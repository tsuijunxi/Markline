//
//  MarklineDocumentBuilder.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.api

import com.tsuijunxi.markline.native_.utils.Logger
import com.tsuijunxi.markline.native_.plugin.CustomViewGeneratorManager
import com.tsuijunxi.markline.native_.plugin.ICustomViewGenerator
import java.io.Closeable

/** Single-use synchronous builder; build() always releases the builder's native resources. */
class MarklineDocumentBuilder(private val param: MarklineParam) : Closeable {

    private val customViewGenerator: CustomViewGeneratorManager
    private var nDocumentBuilder: Long = 0
    private var closed = false

    init {
        MarklineEngine.requireInitialized()
        customViewGenerator = CustomViewGeneratorManager(param.customViews)
    }

    /** Legacy wrapper API; register before build(). Prefer MarklineParam.customViews for main-thread View creation and automatic rebuilds. */
    @Synchronized fun registerViewGenerator(name: String, generator: ICustomViewGenerator) {
        check(!closed && nDocumentBuilder == 0L) { "View generators must be registered before build()" }
        customViewGenerator.registerViewGenerator(name, generator)
    }

    /** Returns a caller-owned document, or null on failure. Run heavy builds off the UI thread. */
    @Synchronized fun build(): MarklineDocument? {
        check(!closed && nDocumentBuilder == 0L) { "MarklineDocumentBuilder instances are single-use" }
        return try {
            val resolvedParam = param.withLayoutStyle(param.layoutStyle ?: MarklineConfig.snapshot())
            nDocumentBuilder = nParse(resolvedParam, customViewGenerator.nPtr)
            if (nDocumentBuilder == 0L) return null
            val nDocument = nBuild(nDocumentBuilder, param.content, resolvedParam.presentationSourceEnd)
            if (nDocument == 0L) return null
            val document = MarklineDocument(nDocument, resolvedParam)
            document.captureCustomViews()
            Logger.d("MarklineDocumentBuilder") { "MarklineDocumentBuilder build called! hashCode=$nDocument" }
            document
        } finally {
            close()
        }
    }

    /** Idempotent; does not close a document returned by build(). */
    @Synchronized override fun close() {
        if (closed) return
        closed = true
        Logger.d("MarklineDocumentBuilder") { "MarklineDocumentBuilder finalize called! hashCode=$this" }
        if (nDocumentBuilder != 0L) {
            nFinalize(nDocumentBuilder)
            nDocumentBuilder = 0L
        }
        customViewGenerator.close()
    }


    companion object {
        @JvmStatic internal fun activeNativeBuilderHandlesForTesting(): Int = nActiveBuilderHandleCount()

        @JvmStatic internal fun activeNativeDocumentHandlesForTesting(): Int = nActiveDocumentHandleCount()

        private external fun nFinalize(ptr: Long)

        private external fun nParse(param: MarklineParam, generatorPtr: Long): Long

        private external fun nBuild(nBuilder: Long, content: String, presentationSourceEnd: Long): Long

        private external fun nActiveBuilderHandleCount(): Int

        private external fun nActiveDocumentHandleCount(): Int
    }
}
