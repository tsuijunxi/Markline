//
//  DocumentBuildSession.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.runtime

import com.tsuijunxi.markline.BuildConfig
import com.tsuijunxi.markline.api.MarklineConfig
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineParam

import com.tsuijunxi.markline.native_.utils.Logger
import com.tsuijunxi.markline.native_.plugin.CustomElementProviderManager
import java.io.Closeable

/** Single-use synchronous builder; build() always releases the builder's native resources. */
internal class DocumentBuildSession(private val param: MarklineParam) : Closeable {

    private val customViewGenerator: CustomElementProviderManager
    private var nDocumentBuilder: Long = 0
    private var closed = false

    init {
        MarklineEngine.requireInitialized()
        customViewGenerator = CustomElementProviderManager(param.customElements, param.foregroundColor, param.backgroundColor)
    }

    /** Returns a caller-owned document, or null on failure. Run heavy builds off the UI thread. */
    @Synchronized fun build(): MarklineDocument? {
        check(!closed && nDocumentBuilder == 0L) { "DocumentBuildSession instances are single-use" }
        return try {
            val resolvedParam = param.withLayoutStyle(param.layoutStyle ?: MarklineConfig.snapshot())
            nDocumentBuilder = nParse(resolvedParam, customViewGenerator.nPtr)
            if (nDocumentBuilder == 0L) return null
            val nDocument = nBuild(nDocumentBuilder, param.content, resolvedParam.presentationSourceEnd)
            if (nDocument == 0L) return null
            val document = MarklineDocument(nDocument, resolvedParam)
            document.captureCustomViews()
            Logger.d("DocumentBuildSession") { "DocumentBuildSession build called! hashCode=$nDocument" }
            document
        } finally {
            close()
        }
    }

    /** Idempotent; does not close a document returned by build(). */
    @Synchronized override fun close() {
        if (closed) return
        closed = true
        Logger.d("DocumentBuildSession") { "DocumentBuildSession finalize called! hashCode=$this" }
        if (nDocumentBuilder != 0L) {
            nFinalize(nDocumentBuilder)
            nDocumentBuilder = 0L
        }
        customViewGenerator.close()
    }


    companion object {
        @JvmStatic internal fun activeNativeBuilderHandlesForTesting(): Int = if (BuildConfig.DEBUG) nActiveBuilderHandleCount() else 0

        @JvmStatic internal fun activeNativeDocumentHandlesForTesting(): Int = if (BuildConfig.DEBUG) nActiveDocumentHandleCount() else 0

        private external fun nFinalize(ptr: Long)

        private external fun nParse(param: MarklineParam, generatorPtr: Long): Long

        private external fun nBuild(nBuilder: Long, content: String, presentationSourceEnd: Long): Long

        private external fun nActiveBuilderHandleCount(): Int

        private external fun nActiveDocumentHandleCount(): Int
    }
}
