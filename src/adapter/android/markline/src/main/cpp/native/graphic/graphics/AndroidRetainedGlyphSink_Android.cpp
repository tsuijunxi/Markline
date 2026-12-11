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

#include <memory>
#include <type_traits>

namespace md {
namespace {

struct GlobalGraphicsRef {
    explicit GlobalGraphicsRef(jobject graphics) {
        JNIEnv* env = JNIRuntime::environment();
        if (env && graphics) value = env->NewGlobalRef(graphics);
    }
    ~GlobalGraphicsRef() {
        JNIEnv* env = JNIRuntime::environment();
        if (env && value) env->DeleteGlobalRef(value);
    }
    jobject value = nullptr;
};

}

AndroidGlyphDrawSink AndroidRetainedGlyphSinkFactory::create(jobject javaGraphics2D, const AndroidFontCatalogSnapshot& fonts) {
    const std::shared_ptr<GlobalGraphicsRef> graphics = std::make_shared<GlobalGraphicsRef>(javaGraphics2D);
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
        // JNI copies synchronously. Corresponding signed/unsigned integer types
        // may alias, so no intermediate glyph-id vector is needed.
        static_assert(std::is_same<std::make_unsigned<jint>::type, uint32_t>::value, "JNI and glyph IDs must have corresponding integer types");
        const auto count = static_cast<jsize>(request.glyphIds.size());
        JniScopedLocalRef<jintArray> javaIds(env, env->NewIntArray(count));
        JniScopedLocalRef<jfloatArray> javaPositions(env, env->NewFloatArray(static_cast<jsize>(request.positions.size())));
        JniScopedLocalRef<jstring> javaFontId(env, JNIValueBridge::toJavaString(env, request.stableFontId));
        if (!javaIds.get() || !javaPositions.get() || !javaFontId.get()) {
            jniExceptionPendingAndClear(env);
            return AndroidGlyphSinkStatus::InvocationFailed;
        }
        env->SetIntArrayRegion(javaIds.get(), 0, count, reinterpret_cast<const jint*>(request.glyphIds.data()));
        env->SetFloatArrayRegion(javaPositions.get(), 0, static_cast<jsize>(request.positions.size()), request.positions.data());
        const jint status = env->CallIntMethod(graphics->value, drawRetainedGlyphs, javaIds.get(), javaPositions.get(), javaFontId.get(),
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
