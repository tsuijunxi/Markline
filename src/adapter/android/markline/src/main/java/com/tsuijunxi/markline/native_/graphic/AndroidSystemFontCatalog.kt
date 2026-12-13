//
//  AndroidSystemFontCatalog.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import java.io.File

internal object AndroidSystemFontCatalog {
    private const val SOURCE_PREFIX = "system-font/"
    private const val FONT_DIRECTORY = "/system/fonts"
    @Volatile private var installed = false

    fun installIfAvailable(): Boolean {
        if (installed || AndroidFontCatalogHost.generation() > 0L) return true

        val faces = mutableListOf<AndroidFontFaceManifest>()
        addFace(faces, "Roboto", "Roboto-Regular.ttf", 400, false, true, listOf("Latn", "Cyrl", "Grek"), listOf("en"))
        addFace(faces, "Roboto", "Roboto-Bold.ttf", 700, false, false, listOf("Latn", "Cyrl", "Grek"), listOf("en"))
        addFace(faces, "Roboto", "Roboto-Italic.ttf", 400, true, false, listOf("Latn", "Cyrl", "Grek"), listOf("en"))
        addFace(faces, "Roboto", "Roboto-BoldItalic.ttf", 700, true, false, listOf("Latn", "Cyrl", "Grek"), listOf("en"))
        addFace(faces, "monospace", "DroidSansMono.ttf", 400, false, false, listOf("Latn", "Cyrl", "Grek"), listOf("en"))
        // Some system images ship variable Roboto without separate bold/italic files.
        // Keep real static faces available for style fallback, including bold italic.
        for ((suffix, weight, italic) in listOf(
            Triple("Regular", 400, false), Triple("Bold", 700, false),
            Triple("Italic", 400, true), Triple("BoldItalic", 700, true)
        )) {
            addFace(faces, "Source Sans Pro", "SourceSansPro-$suffix.ttf", weight, italic, false, listOf("Latn", "Cyrl", "Grek"), listOf("en"))
        }
        addFirstAvailableFace(
            faces, "Noto Sans CJK",
            listOf("NotoSansCJK-Regular.ttc", "NotoSansCJK-Regular.otf"),
            listOf("Hani", "Hans", "Hant", "Hira", "Kana", "Hang"),
            listOf("zh", "ja", "ko"))
        addFirstAvailableFace(
            faces, "Noto Sans CJK",
            listOf("NotoSansCJK-Bold.ttc", "NotoSansCJK-Bold.otf"),
            listOf("Hani", "Hans", "Hant", "Hira", "Kana", "Hang"),
            listOf("zh", "ja", "ko"), weight = 700)
        addFirstAvailableFace(
            faces, "Noto Sans Arabic",
            listOf("NotoNaskhArabic-Regular.ttf", "NotoSansArabic-Regular.ttf"),
            listOf("Arab"), listOf("ar", "fa", "ur"))
        addFace(faces, "Noto Sans Hebrew", "NotoSansHebrew-Regular.ttf", 400, false, false, listOf("Hebr"), listOf("he"))
        // Android releases and OEMs ship either static or variable Noto faces.
        // Register one available face per script rather than loading every variant.
        for ((name, script, locales) in listOf(
            Triple("Devanagari", "Deva", listOf("hi", "mr", "ne")),
            Triple("Bengali", "Beng", listOf("bn")),
            Triple("Tamil", "Taml", listOf("ta")),
            Triple("Telugu", "Telu", listOf("te")),
            Triple("Malayalam", "Mlym", listOf("ml")),
            Triple("Thai", "Thai", listOf("th"))
        )) {
            addFirstAvailableFace(faces, "Noto Sans $name",
                listOf("NotoSans$name-Regular.ttf", "NotoSans$name-VF.ttf",
                    "NotoSans${name}UI-Regular.ttf", "NotoSans${name}UI-VF.ttf"),
                listOf(script), locales)
        }
        // Android can split regional indicators into a separate emoji font.
        for (fileName in listOf("NotoColorEmoji.ttf", "NotoColorEmojiFlags.ttf")) {
            systemFontFile(fileName)?.let {
                faces += AndroidFontFaceManifest(
                    logicalFamily = "Noto Color Emoji",
                    assetPath = sourceFor(it),
                    emoji = true,
                    scripts = listOf("Zsye"),
                    locales = listOf("und"))
            }
        }
        if (faces.isEmpty()) return false

        installed = AndroidFontCatalogHost.install(AndroidFontCatalogManifest(1L, faces))
        return installed
    }

    fun fileForSource(source: String): File? {
        if (!source.startsWith(SOURCE_PREFIX)) return null
        val name = source.removePrefix(SOURCE_PREFIX)
        if (name.isEmpty() || name.contains('/') || name.contains('\\') || name == "." || name == "..") {
            return null
        }
        return systemFontFile(name)
    }

    private fun addFirstAvailableFace(
        faces: MutableList<AndroidFontFaceManifest>,
        family: String,
        fileNames: List<String>,
        scripts: List<String>,
        locales: List<String>,
        weight: Int = 400
    ) {
        val file = fileNames.asSequence().mapNotNull(::systemFontFile).firstOrNull() ?: return
        faces += AndroidFontFaceManifest(logicalFamily = family, assetPath = sourceFor(file), weight = weight, scripts = scripts, locales = locales)
    }

    private fun addFace(
        faces: MutableList<AndroidFontFaceManifest>,
        family: String,
        fileName: String,
        weight: Int,
        italic: Boolean,
        defaultSans: Boolean,
        scripts: List<String>,
        locales: List<String>
    ) {
        val file = systemFontFile(fileName) ?: return
        faces += AndroidFontFaceManifest(
            logicalFamily = family,
            assetPath = sourceFor(file),
            weight = weight,
            italic = italic,
            defaultSans = defaultSans,
            scripts = scripts,
            locales = locales)
    }

    private fun systemFontFile(name: String): File? = File(FONT_DIRECTORY, name).takeIf { it.isFile && it.canRead() }

    private fun sourceFor(file: File): String = SOURCE_PREFIX + file.name
}
