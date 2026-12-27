//
//  AndroidFontCatalogHost.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import androidx.annotation.Keep
import android.graphics.fonts.Font
import android.graphics.fonts.FontStyle
import android.os.Build
import com.tsuijunxi.markline.api.MarklineEngine

@Keep
data class AndroidFontFaceManifest(
    val logicalFamily: String,
    val assetPath: String,
    val expectedStableFontId: String = "",
    val faceIndex: Int = 0,
    val weight: Int = 400,
    val italic: Boolean = false,
    val defaultSans: Boolean = false,
    val emoji: Boolean = false,
    val scripts: List<String> = emptyList(),
    val locales: List<String> = emptyList()
)

@Keep
data class AndroidFontCatalogManifest(val generation: Long, val faces: List<AndroidFontFaceManifest>)

@Keep
object AndroidFontCatalogHost {
    private val retainedFonts = AndroidRetainedGlyphFontRegistry()
    @Volatile private var installedManifest: AndroidFontCatalogManifest? = null

    @JvmStatic
    @Synchronized
    fun install(manifest: AndroidFontCatalogManifest): Boolean {
        if (manifest.generation <= 0 || manifest.faces.isEmpty()) return false
        if (manifest.faces.any { !validFace(it) }) return false
        val faces = manifest.faces
        val installed = nativeInstall(
            manifest.generation,
            faces.map { it.logicalFamily.trim() }.toTypedArray(),
            faces.map { it.assetPath.trim().replace('\\', '/') }.toTypedArray(),
            faces.map { it.expectedStableFontId }.toTypedArray(),
            faces.map { it.faceIndex }.toIntArray(),
            faces.map { it.weight }.toIntArray(),
            faces.map { (if (it.italic) 1 else 0) or (if (it.defaultSans) 2 else 0) or (if (it.emoji) 4 else 0) }.toIntArray(),
            faces.map { it.scripts.joinToString(",") }.toTypedArray(),
            faces.map { it.locales.joinToString(",") }.toTypedArray()
        )
        if (!installed) return false
        val runtimeFonts = mutableMapOf<String, Any>()
        if (Build.VERSION.SDK_INT >= 29) {
            val assets = MarklineEngine.application?.assets
            if (assets != null) {
                faces.forEach { face ->
                    val normalizedPath = face.assetPath.trim().replace('\\', '/')
                    val stableId = nativeStableFontId(normalizedPath, face.faceIndex, face.weight, face.italic)
                    if (!stableId.isNullOrBlank()) {
                        val file = AndroidSystemFontCatalog.fileForSource(normalizedPath)
                        val create = {
                            try {
                                val shared = file?.let {
                                    RegisteredSystemFonts.find(it.path, face.faceIndex, face.weight, face.italic)
                                }
                                shared ?: (file?.let { Font.Builder(it) } ?: Font.Builder(assets, normalizedPath))
                                    .setTtcIndex(face.faceIndex)
                                    .setWeight(face.weight)
                                    .setSlant(if (face.italic) FontStyle.FONT_SLANT_ITALIC else FontStyle.FONT_SLANT_UPRIGHT)
                                    .build()
                            } catch (_: Exception) {
                                // The native catalog remains valid. Use the typed drawing fallback.
                                null
                            }
                        }
                        if (file != null) {
                            runtimeFonts[stableId] = AndroidRetainedGlyphFontRegistry.PendingFont(create)
                        } else {
                            create()?.let { runtimeFonts[stableId] = it }
                        }
                    }
                }
            }
        }
        if (!retainedFonts.publish(manifest.generation, runtimeFonts)) return false
        installedManifest = manifest
        return true
    }

    @JvmStatic
    @Synchronized
    fun register(faces: List<AndroidFontFaceManifest>): Boolean {
        if (faces.isEmpty()) return false
        val replacementKeys = faces.map { Triple(it.logicalFamily.trim(), it.weight, it.italic) }.toSet()
        val retained = installedManifest?.faces.orEmpty().filterNot {
            replacementKeys.contains(Triple(it.logicalFamily.trim(), it.weight, it.italic))
        }
        val nextGeneration = maxOf(generation(), installedManifest?.generation ?: 0L) + 1L
        return install(AndroidFontCatalogManifest(nextGeneration, retained + faces))
    }

    @JvmStatic
    fun generation(): Long = nativeGeneration()

    @JvmStatic
    fun lastRolloverGeneration(): Long = nativeLastRolloverGeneration()

    @JvmStatic
    fun fontResolver(): AndroidRetainedGlyphCanvasBackend.FontResolver = retainedFonts

    @JvmStatic
    fun stableFontId(assetPath: String, faceIndex: Int = 0): String? = nativeStableFontId(assetPath.trim().replace('\\', '/'), faceIndex, 0, false)

    @JvmStatic
    fun shapeFirstGlyph(assetPath: String, text: String, faceIndex: Int = 0): Int = nativeShapeFirstGlyph(assetPath.trim().replace('\\', '/'), faceIndex, text)

    @JvmStatic
    fun shapeFallbackFirstGlyph(requestedFamily: String, text: String): Int = nativeShapeFallbackFirstGlyph(requestedFamily.trim(), text)

    private fun validFace(face: AndroidFontFaceManifest): Boolean {
        val path = face.assetPath.trim().replace('\\', '/')
        return face.logicalFamily.isNotBlank() && path.isNotBlank() && !path.startsWith('/') &&
            path.split('/').none { it == ".." } && face.faceIndex >= 0 && face.weight in 1..1000
    }

    @JvmStatic private external fun nativeInstall(
        generation: Long,
        families: Array<String>,
        assets: Array<String>,
        expectedIds: Array<String>,
        faceIndices: IntArray,
        weights: IntArray,
        flags: IntArray,
        scripts: Array<String>,
        locales: Array<String>
    ): Boolean

    @JvmStatic private external fun nativeGeneration(): Long
    @JvmStatic private external fun nativeLastRolloverGeneration(): Long
    @JvmStatic private external fun nativeStableFontId(assetPath: String, faceIndex: Int, weight: Int, italic: Boolean): String?
    @JvmStatic private external fun nativeShapeFirstGlyph(assetPath: String, faceIndex: Int, text: String): Int
    @JvmStatic private external fun nativeShapeFallbackFirstGlyph(requestedFamily: String, text: String): Int
}
