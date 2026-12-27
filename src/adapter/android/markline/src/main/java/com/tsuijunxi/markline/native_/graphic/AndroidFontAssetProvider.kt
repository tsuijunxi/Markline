//
//  AndroidFontAssetProvider.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import android.graphics.fonts.Font
import android.graphics.fonts.FontStyle
import android.graphics.fonts.SystemFonts
import android.os.Build
import androidx.annotation.Keep
import com.tsuijunxi.markline.api.MarklineEngine
import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer

@Keep
object AndroidFontAssetProvider {
    private const val MAX_FONT_BYTES = 64 * 1024 * 1024

    // Called from native only after opening and validating a /system/fonts file.
    @Keep
    @JvmStatic
    private fun systemBuffer(path: String, index: Int, weight: Int, italic: Boolean): ByteBuffer? {
        if (Build.VERSION.SDK_INT < 29) return null
        return try {
            RegisteredSystemFonts.find(path, index, weight, italic)?.buffer
                ?.takeIf { it.isDirect && it.isReadOnly }
        } catch (_: Exception) {
            null
        }
    }

    @Keep
    @JvmStatic
    fun readAsset(path: String?): ByteArray? {
        val normalized = path?.trim()?.replace('\\', '/') ?: return null
        if (normalized.isEmpty() || normalized.startsWith('/') ||
            normalized.split('/').any { it == ".." }) return null
        return try {
            val systemFile = AndroidSystemFontCatalog.fileForSource(normalized)
            val input = systemFile?.inputStream()
                ?: MarklineEngine.application?.assets?.open(normalized)
                ?: return null
            input.use {
                val output = ByteArrayOutputStream()
                val buffer = ByteArray(16 * 1024)
                var total = 0
                while (true) {
                    val read = it.read(buffer)
                    if (read < 0) break
                    total += read
                    if (total > MAX_FONT_BYTES) return null
                    output.write(buffer, 0, read)
                }
                output.toByteArray()
            }
        } catch (_: Exception) {
            null
        }
    }
}

// Keep framework types outside the API 21–28 loading path. Index metadata once,
// without asking for buffers of fonts outside the Markline catalog.
@android.annotation.TargetApi(29)
internal object RegisteredSystemFonts {
    private val byPath by lazy {
        try {
            SystemFonts.getAvailableFonts().groupBy { it.file?.path }
        } catch (_: Exception) {
            emptyMap()
        }
    }

    fun find(path: String, index: Int, weight: Int, italic: Boolean): Font? {
        val slant = if (italic) FontStyle.FONT_SLANT_ITALIC else FontStyle.FONT_SLANT_UPRIGHT
        // The manifest uses default axes. Matching only by filename can change
        // glyphs in a collection or select a different variable font instance.
        return try {
            byPath[path]?.firstOrNull {
                it.ttcIndex == index && it.style.weight == weight && it.style.slant == slant &&
                    it.axes.isNullOrEmpty()
            }
        } catch (_: Exception) {
            null
        }
    }
}
