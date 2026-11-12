//
//  AndroidGlyphPathSink_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidGlyphPathSink_Android.h"

#include "jni_def.h"
#include "JniScopedResource.h"

#include <memory>
#include <vector>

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

void appendPoint(std::vector<jfloat>& points, double x, double y) {
    points.push_back(static_cast<jfloat>(x));
    points.push_back(static_cast<jfloat>(y));
}

}

AndroidGlyphPathSink AndroidGlyphPathSinkFactory::create(jobject javaGraphics2D) {
    const std::shared_ptr<GlobalGraphicsRef> graphics = std::make_shared<GlobalGraphicsRef>(javaGraphics2D);
    return [graphics](const AndroidGlyphPathDrawRequest& request) {
        JNIEnv* env = JNIRuntime::environment();
        const jmethodID drawGlyphPathCommands = JNIRuntime::bindings().graphics.drawGlyphPathCommands;
        if (!env || !graphics->value || !drawGlyphPathCommands) {
            return AndroidGlyphPathSinkStatus::CanvasUnavailable;
        }
        std::vector<jint> verbs;
        std::vector<jfloat> points;
        verbs.reserve(request.commands.size());
        points.reserve(request.commands.size() * 6);
        for (const GlyphOutlineCommand& command : request.commands) {
            verbs.push_back(static_cast<jint>(command.verb));
            switch (command.verb) {
                case GlyphOutlineVerb::MoveTo:
                case GlyphOutlineVerb::LineTo:
                    appendPoint(points, command.x1, command.y1);
                    break;
                case GlyphOutlineVerb::QuadTo:
                    appendPoint(points, command.x1, command.y1);
                    appendPoint(points, command.x2, command.y2);
                    break;
                case GlyphOutlineVerb::CubicTo:
                    appendPoint(points, command.x1, command.y1);
                    appendPoint(points, command.x2, command.y2);
                    appendPoint(points, command.x3, command.y3);
                    break;
                case GlyphOutlineVerb::Close:
                    break;
            }
        }
        JniScopedLocalRef<jintArray> javaVerbs(env, env->NewIntArray(static_cast<jsize>(verbs.size())));
        JniScopedLocalRef<jfloatArray> javaPoints(env, env->NewFloatArray(static_cast<jsize>(points.size())));
        if (!javaVerbs.get() || !javaPoints.get()) {
            jniExceptionPendingAndClear(env);
            return AndroidGlyphPathSinkStatus::InvocationFailed;
        }
        if (!verbs.empty()) env->SetIntArrayRegion(javaVerbs.get(), 0, static_cast<jsize>(verbs.size()), verbs.data());
        if (!points.empty()) env->SetFloatArrayRegion(javaPoints.get(), 0, static_cast<jsize>(points.size()), points.data());
        const jint status = env->CallIntMethod(graphics->value, drawGlyphPathCommands, javaVerbs.get(), javaPoints.get(), static_cast<jfloat>(request.boldStrokeWidth));
        if (jniExceptionPendingAndClear(env)) {
            return AndroidGlyphPathSinkStatus::InvocationFailed;
        }
        if (status == 0) return AndroidGlyphPathSinkStatus::Drawn;
        if (status == 1) return AndroidGlyphPathSinkStatus::CanvasUnavailable;
        return AndroidGlyphPathSinkStatus::InvocationFailed;
    };
}

}
