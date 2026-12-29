//
//  AndroidFontCatalogHost_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontCatalogHost_Android.h"

#include "AndroidFontAssetProvider_Android.h"
#include "AndroidOwnedFontShaper.h"
#include "AndroidFontFallbackResolver.h"
#include "JniScopedResource.h"
#include "jni_helper.h"

#include <jni.h>
#include <sstream>

namespace md {
namespace {

class AndroidFontManifestBridge final {
public:
    static std::string stringAt(JNIEnv* env, jobjectArray values, jsize index) {
        JniScopedLocalRef<jstring> value(env, static_cast<jstring>(env->GetObjectArrayElement(values, index)));
        if (!value.get() || jniExceptionPendingAndClear(env)) return {};
        return JNIValueBridge::toString(env, value.get());
    }

    static std::vector<std::string> splitList(const std::string& encoded) {
        std::vector<std::string> values;
        std::istringstream stream(encoded);
        std::string value;
        while (std::getline(stream, value, ',')) {
            if (!value.empty()) values.push_back(value);
        }
        return values;
    }

    static bool hasMatchingLengths(JNIEnv* env, jsize count, jobjectArray families, jobjectArray assets, jobjectArray expectedIds, jintArray faceIndices,
        jintArray weights, jintArray flags, jobjectArray scripts, jobjectArray locales) {
        return count > 0 && env->GetArrayLength(families) == count && env->GetArrayLength(assets) == count && env->GetArrayLength(expectedIds) == count &&
               env->GetArrayLength(faceIndices) == count && env->GetArrayLength(weights) == count && env->GetArrayLength(flags) == count &&
               env->GetArrayLength(scripts) == count && env->GetArrayLength(locales) == count;
    }
};

}

AndroidFontCatalogRegistry& AndroidFontCatalogHost::registry() {
    static AndroidFontCatalogRegistry value(AndroidPlatformFontProvider::runtime());
    return value;
}

AndroidFontCatalogSnapshot AndroidFontCatalogHost::snapshot() {
    return registry().snapshot();
}

GenerationObserverNotification AndroidFontCatalogHost::lastRolloverNotification() {
    return registry().lastGenerationNotification();
}

}

extern "C" JNIEXPORT jboolean JNICALL Java_com_tsuijunxi_markline_native_1_graphic_AndroidFontCatalogHost_nativeInstall(
    JNIEnv* env, jclass, jlong generation, jobjectArray families, jobjectArray assets,
    jobjectArray expectedIds, jintArray faceIndices, jintArray weights, jintArray flags,
    jobjectArray scripts, jobjectArray locales) {
    if (!env || generation <= 0 || !families || !assets || !expectedIds || !faceIndices || !weights || !flags || !scripts || !locales) {
        return JNI_FALSE;
    }
    const jsize count = env->GetArrayLength(families);
    if (!md::AndroidFontManifestBridge::hasMatchingLengths(env, count, families, assets, expectedIds, faceIndices, weights, flags, scripts, locales)) {
        return JNI_FALSE;
    }
    md::JniScopedPrimitiveArray<jintArray, jint> faceValues(env, faceIndices);
    md::JniScopedPrimitiveArray<jintArray, jint> weightValues(env, weights);
    md::JniScopedPrimitiveArray<jintArray, jint> flagValues(env, flags);
    if (!faceValues.get() || !weightValues.get() || !flagValues.get() || md::jniExceptionPendingAndClear(env)) return JNI_FALSE;
    md::AndroidFontCatalogManifest manifest;
    manifest.generation = static_cast<uint64_t>(generation);
    manifest.faces.reserve(static_cast<size_t>(count));
    for (jsize i = 0; i < count; ++i) {
        md::AndroidFontManifestFace face;
        face.logicalFamily = md::AndroidFontManifestBridge::stringAt(env, families, i);
        face.assetPath = md::AndroidFontManifestBridge::stringAt(env, assets, i);
        face.expectedStableFontId = md::AndroidFontManifestBridge::stringAt(env, expectedIds, i);
        face.faceIndex = static_cast<unsigned int>(faceValues.get()[i]);
        face.weight = weightValues.get()[i];
        face.italic = (flagValues.get()[i] & 1) != 0;
        face.defaultSans = (flagValues.get()[i] & 2) != 0;
        face.emoji = (flagValues.get()[i] & 4) != 0;
        face.scripts = md::AndroidFontManifestBridge::splitList(md::AndroidFontManifestBridge::stringAt(env, scripts, i));
        face.locales = md::AndroidFontManifestBridge::splitList(md::AndroidFontManifestBridge::stringAt(env, locales, i));
        manifest.faces.push_back(std::move(face));
    }
    if (md::jniExceptionPendingAndClear(env)) return JNI_FALSE;
    return md::AndroidFontCatalogHost::registry().replace(manifest).published ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_native_1_graphic_AndroidFontCatalogHost_nativeLastRolloverGeneration(JNIEnv*, jclass) {
    return static_cast<jlong>(md::AndroidFontCatalogHost::lastRolloverNotification().generation);
}

extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_native_1_graphic_AndroidFontCatalogHost_nativeGeneration(JNIEnv*, jclass) {
    return static_cast<jlong>(md::AndroidFontCatalogHost::snapshot().generation);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_tsuijunxi_markline_native_1_graphic_AndroidFontCatalogHost_nativeStableFontId(
    JNIEnv* env, jclass, jstring assetPath, jint faceIndex, jint weight, jboolean italic) {
    if (!env || !assetPath || faceIndex < 0) return nullptr;
    const std::string path = md::JNIValueBridge::toString(env, assetPath);
    if (md::jniExceptionPendingAndClear(env)) return nullptr;
    const md::AndroidFontCatalogSnapshot snapshot = md::AndroidFontCatalogHost::snapshot();
    if (!snapshot.ownedFonts) return nullptr;
    for (const auto& entry : *snapshot.ownedFonts) {
        const auto& request = entry.second.request;
        // Zero weight is the existing public lookup by file and collection index.
        if (weight > 0 && (request.weight != weight || request.italic != (italic == JNI_TRUE))) continue;
        if (request.assetPath == path && entry.second.faceIndex == static_cast<unsigned int>(faceIndex)) {
            return md::JNIValueBridge::toJavaString(env, entry.first);
        }
    }
    return nullptr;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_tsuijunxi_markline_native_1_graphic_AndroidFontCatalogHost_nativeShapeFirstGlyph(
    JNIEnv* env, jclass, jstring assetPath, jint faceIndex, jstring text) {
    if (!env || !assetPath || !text || faceIndex < 0) return 0;
    const std::string path = md::JNIValueBridge::toString(env, assetPath);
    const std::string content = md::JNIValueBridge::toString(env, text);
    if (md::jniExceptionPendingAndClear(env)) return 0;
    const md::AndroidFontCatalogSnapshot snapshot = md::AndroidFontCatalogHost::snapshot();
    if (!snapshot.ownedFonts) return 0;
    for (const auto& entry : *snapshot.ownedFonts) {
        const md::AndroidOwnedFontBlob& font = entry.second;
        if (font.request.assetPath != path || font.faceIndex != static_cast<unsigned int>(faceIndex)) continue;
        md::TextShaperOptions options;
        options.fontSize = 32;
        const md::AndroidOwnedFontShapeResult shaped = md::AndroidOwnedFontShaper::shape(font.materialized(), content, options, "Latn");
        if (!shaped.ready() || shaped.shapedRun.glyphs.empty()) return 0;
        return static_cast<jint>(shaped.shapedRun.glyphs.front().glyphId);
    }
    return 0;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_tsuijunxi_markline_native_1_graphic_AndroidFontCatalogHost_nativeShapeFallbackFirstGlyph(
    JNIEnv* env, jclass, jstring requestedFamily, jstring text) {
    if (!env || !requestedFamily || !text) return 0;
    const std::string family = md::JNIValueBridge::toString(env, requestedFamily);
    const std::string content = md::JNIValueBridge::toString(env, text);
    if (md::jniExceptionPendingAndClear(env)) return 0;
    const md::AndroidFontCatalogSnapshot snapshot = md::AndroidFontCatalogHost::snapshot();
    if (!snapshot.catalog || !snapshot.ownedFonts) return 0;
    md::AndroidFontFallbackResolver resolver(snapshot.catalog, snapshot.ownedFonts, md::AndroidPlatformFontProvider::runtime());
    md::AndroidFontCatalogRequest request;
    request.preferredFamilies = {family};
    request.script = "Zzzz";
    request.locale = "und";
    const md::AndroidFontFallbackResolution fallback = resolver.resolve(request, 'M');
    if (!fallback.ready() || fallback.selectedReason != md::AndroidFontMatchReason::DefaultSansFallback) return 0;
    md::TextShaperOptions options;
    options.fontSize = 32;
    const md::AndroidOwnedFontShapeResult shaped = md::AndroidOwnedFontShaper::shape(fallback.selectedFont(), content, options, "Latn");
    if (!shaped.ready() || shaped.shapedRun.glyphs.empty()) return 0;
    return static_cast<jint>(shaped.shapedRun.glyphs.front().glyphId);
}
