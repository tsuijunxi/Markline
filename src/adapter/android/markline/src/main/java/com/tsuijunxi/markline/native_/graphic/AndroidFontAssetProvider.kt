//
//  AndroidFontAssetProvider.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import androidx.annotation.Keep
import com.tsuijunxi.markline.api.MarklineInitializer
import java.io.ByteArrayOutputStream

@Keep
object AndroidFontAssetProvider {
    private const val MAX_FONT_BYTES = 64 * 1024 * 1024

    @Keep
    @JvmStatic
    fun readAsset(path: String?): ByteArray? {
        val normalized = path?.trim()?.replace('\\', '/') ?: return null
        if (normalized.isEmpty() || normalized.startsWith('/') ||
            normalized.split('/').any { it == ".." }) return null
        return try {
            val systemFile = AndroidSystemFontCatalog.fileForSource(normalized)
            val input = systemFile?.inputStream()
                ?: MarklineInitializer.application?.assets?.open(normalized)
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
