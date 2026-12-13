//
//  AndroidRetainedGlyphSink_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidRetainedGlyphSink_Android.h"
#include "AndroidFontStyleSynthesis.h"

#include "jni_def.h"
#include "jni_helper.h"
#include "JniScopedResource.h"
#include "DiagnosticTimer.h"

#include <memory>
#include <type_traits>
#include <limits>
#include <unordered_map>

namespace md {
namespace {

#if defined(DEBUG) && DEBUG
// Opt-in, thread-local instrumentation used by the JNI drawing regression.
// Release contains neither these counters nor the test JNI entry point.
struct GlyphJniStats {
    bool enabled = false;
    jlong calls = 0, arrays = 0, strings = 0, copiedBytes = 0, prepareNanoseconds = 0;
};
thread_local GlyphJniStats glyphJniStats;
#endif

struct PaintJniResources {
    explicit PaintJniResources(jobject graphics) {
        JNIEnv* env = JNIRuntime::environment();
        if (env && graphics) value = env->NewGlobalRef(graphics);
    }
    ~PaintJniResources() {
        JNIEnv* env = JNIRuntime::environment();
        if (env) {
            if (value) env->DeleteGlobalRef(value);
            for (const auto& entry : buffers) {
                env->DeleteGlobalRef(entry.second.ids);
                env->DeleteGlobalRef(entry.second.positions);
            }
            for (const auto& entry : fontIds) env->DeleteGlobalRef(entry.second);
        }
    }

    // Exact-length arrays avoid passing unused capacity through Canvas JNI.
    // This bounded cache is discarded with the single native paint invocation.
    struct Buffers { jintArray ids; jfloatArray positions; };
    static constexpr jsize maxReusableGlyphs = 4096;
    static constexpr size_t maxBufferSizes = 16;
    static constexpr size_t maxFontIds = 16;
    jobject value = nullptr;
    std::unordered_map<jsize, Buffers> buffers;
    jsize retainedGlyphCapacity = 0;
    std::unordered_map<const void*, jstring> fontIds;
};

}

AndroidGlyphDrawSink AndroidRetainedGlyphSinkFactory::create(jobject javaGraphics2D, const AndroidFontCatalogSnapshot& fonts) {
    const std::shared_ptr<PaintJniResources> graphics = std::make_shared<PaintJniResources>(javaGraphics2D);
    return [graphics, fonts](const AndroidGlyphDrawRequest& request) {
        if (!fonts.ownedFonts || request.fontGeneration != fonts.generation) return AndroidGlyphSinkStatus::FontUnavailable;
        const auto font = fonts.ownedFonts->find(request.stableFontId);
        if (font == fonts.ownedFonts->end()) return AndroidGlyphSinkStatus::FontUnavailable;
        const float boldStrokeWidth = androidSyntheticBoldStrokeWidth(request.fontSize, request.fontStyle, font->second.request.weight, request.containsColorGlyphs);
        JNIEnv* env = JNIRuntime::environment();
        const jmethodID drawRetainedGlyphs = JNIRuntime::bindings().graphics.drawRetainedGlyphs;
        if (!env || !graphics->value || !drawRetainedGlyphs) {
            return AndroidGlyphSinkStatus::CanvasUnavailable;
        }
#if defined(DEBUG) && DEBUG
        const DiagnosticTimer prepareTimer(glyphJniStats.enabled);
        if (glyphJniStats.enabled) {
            ++glyphJniStats.calls;
            glyphJniStats.copiedBytes += request.glyphIds.size() * sizeof(jint) + request.positions.size() * sizeof(jfloat);
        }
#endif
        // JNI copies synchronously. Corresponding signed/unsigned integer types
        // may alias, so no intermediate glyph-id vector is needed.
        static_assert(std::is_same<std::make_unsigned<jint>::type, uint32_t>::value, "JNI and glyph IDs must have corresponding integer types");
        if (request.glyphIds.size() > static_cast<size_t>(std::numeric_limits<jsize>::max() / 2)) return AndroidGlyphSinkStatus::InvocationFailed;
        const auto count = static_cast<jsize>(request.glyphIds.size());
        JniScopedLocalRef<jintArray> transientIds(env);
        JniScopedLocalRef<jfloatArray> transientPositions(env);
        jintArray javaIds = nullptr;
        jfloatArray javaPositions = nullptr;
        const auto existing = graphics->buffers.find(count);
        if (existing != graphics->buffers.end()) {
            javaIds = existing->second.ids;
            javaPositions = existing->second.positions;
        } else {
            transientIds.reset(env->NewIntArray(count));
            if (transientIds.get()) transientPositions.reset(env->NewFloatArray(count * 2));
            javaIds = transientIds.get();
            javaPositions = transientPositions.get();
#if defined(DEBUG) && DEBUG
            if (glyphJniStats.enabled) glyphJniStats.arrays += 2;
#endif
            if (javaIds && javaPositions && graphics->buffers.size() < PaintJniResources::maxBufferSizes &&
                count <= PaintJniResources::maxReusableGlyphs - graphics->retainedGlyphCapacity) {
                auto ids = static_cast<jintArray>(env->NewGlobalRef(javaIds));
                auto positions = ids ? static_cast<jfloatArray>(env->NewGlobalRef(javaPositions)) : nullptr;
                if (!positions) {
                    if (ids) env->DeleteGlobalRef(ids);
                    jniExceptionPendingAndClear(env);
                    return AndroidGlyphSinkStatus::InvocationFailed;
                }
                try { graphics->buffers.emplace(count, PaintJniResources::Buffers{ids, positions}); }
                catch (...) { env->DeleteGlobalRef(ids); env->DeleteGlobalRef(positions); throw; }
                graphics->retainedGlyphCapacity += count;
            }
        }
        JniScopedLocalRef<jstring> transientFontId(env);
        jstring javaFontId = nullptr;
        const void* fontKey = &font->second;
        const auto cached = graphics->fontIds.find(fontKey);
        if (cached != graphics->fontIds.end()) javaFontId = cached->second;
        else if (javaIds && javaPositions) {
            transientFontId.reset(JNIValueBridge::toJavaString(env, request.stableFontId));
            javaFontId = transientFontId.get();
#if defined(DEBUG) && DEBUG
            if (glyphJniStats.enabled) ++glyphJniStats.strings;
#endif
            if (javaFontId && graphics->fontIds.size() < PaintJniResources::maxFontIds) {
                auto retained = static_cast<jstring>(env->NewGlobalRef(javaFontId));
                if (!retained) {
                    jniExceptionPendingAndClear(env);
                    return AndroidGlyphSinkStatus::InvocationFailed;
                }
                try { graphics->fontIds.emplace(fontKey, retained); }
                catch (...) { env->DeleteGlobalRef(retained); throw; }
            }
        }
        if (!javaIds || !javaPositions || !javaFontId) {
            jniExceptionPendingAndClear(env);
            return AndroidGlyphSinkStatus::InvocationFailed;
        }
        env->SetIntArrayRegion(javaIds, 0, count, reinterpret_cast<const jint*>(request.glyphIds.data()));
        if (!jniExceptionPendingAndClear(env)) env->SetFloatArrayRegion(javaPositions, 0, count * 2, request.positions.data());
        else return AndroidGlyphSinkStatus::InvocationFailed;
        if (jniExceptionPendingAndClear(env)) return AndroidGlyphSinkStatus::InvocationFailed;
#if defined(DEBUG) && DEBUG
        if (glyphJniStats.enabled) glyphJniStats.prepareNanoseconds += prepareTimer.elapsedNanoseconds();
#endif
        const jint status = env->CallIntMethod(graphics->value, drawRetainedGlyphs, javaIds, javaPositions, javaFontId,
                                               static_cast<jlong>(request.fontGeneration), static_cast<jfloat>(request.fontSize), static_cast<jfloat>(boldStrokeWidth));
        if (jniExceptionPendingAndClear(env)) {
            return AndroidGlyphSinkStatus::InvocationFailed;
        }
        if (status == 0) return AndroidGlyphSinkStatus::Drawn;
        if (status == 2) return AndroidGlyphSinkStatus::FontUnavailable;
        if (status == 3) return AndroidGlyphSinkStatus::CanvasUnavailable;
        return AndroidGlyphSinkStatus::InvocationFailed;
    };
}

}

#if defined(DEBUG) && DEBUG
extern "C" JNIEXPORT jlongArray JNICALL
Java_com_tsuijunxi_markline_api_MarklineJniGlyphBenchmarkTest_nJniStats(JNIEnv* env, jobject, jboolean reset, jboolean enabled) {
    auto& stats = md::glyphJniStats;
    const jlong values[] = {stats.calls, stats.arrays, stats.strings, stats.copiedBytes, stats.prepareNanoseconds};
    jlongArray result = env->NewLongArray(5);
    if (result) env->SetLongArrayRegion(result, 0, 5, values);
    if (reset) stats = {};
    stats.enabled = enabled;
    return result;
}
#endif
