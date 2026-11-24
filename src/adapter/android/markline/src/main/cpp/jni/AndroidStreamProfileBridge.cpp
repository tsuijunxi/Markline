//
//  AndroidStreamProfileBridge.cpp
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidStreamProfileBridge.h"
#include "AndroidStreamHandleRegistry.h"
#include "DiagnosticConfig.h"
#include "jni_def.h"
#include "jni_helper.h"
#include "JniScopedResource.h"

namespace md {
jlongArray AndroidStreamProfileBridge::renderPayload(JNIEnv* env, StreamRenderStatus status, const StreamRenderResult& result, jlong documentHandle, const StreamBuildProfile& profile, bool hasProfile) {
    const jlong values[] = {static_cast<jlong>(status), static_cast<jlong>(result.revision()), result.finalUpdate() ? 1L : 0L, documentHandle,
        hasProfile ? 1L : 0L, static_cast<jlong>(profile.parse.mode), static_cast<jlong>(profile.parse.inputBytes),
        static_cast<jlong>(profile.parse.parsedBytes), static_cast<jlong>(profile.parse.blockCount),
        static_cast<jlong>(profile.parse.reusedAstBlockCount), static_cast<jlong>(profile.reusedRenderObjectBlockCount),
        static_cast<jlong>(profile.parse.parseNanoseconds), static_cast<jlong>(profile.layoutNanoseconds),
        static_cast<jlong>(profile.totalNanoseconds), profile.renderObjectReuseEnabled ? 1L : 0L,
        static_cast<jlong>(profile.reuseCheckNanoseconds), static_cast<jlong>(profile.cloneNanoseconds),
        static_cast<jlong>(profile.renderObjectBuildNanoseconds), static_cast<jlong>(profile.measureLayoutNanoseconds),
        static_cast<jlong>(profile.publicationNanoseconds),
        static_cast<jlong>(profile.layoutSetupNanoseconds), static_cast<jlong>(profile.measureNanoseconds), static_cast<jlong>(profile.placementNanoseconds), static_cast<jlong>(profile.nodeIdentityNanoseconds), static_cast<jlong>(profile.fragmentProjectionNanoseconds), static_cast<jlong>(profile.interactionIndexNanoseconds),
        static_cast<jlong>(profile.parse.parserNanoseconds), static_cast<jlong>(profile.parse.astCloneNanoseconds), static_cast<jlong>(profile.parse.snapshotNanoseconds),
        static_cast<jlong>(profile.prepareNanoseconds), static_cast<jlong>(profile.baselineCommitNanoseconds)};
    const jsize count = static_cast<jsize>(sizeof(values) / sizeof(values[0]));
    jlongArray payload = env->NewLongArray(count);
    if (payload) env->SetLongArrayRegion(payload, 0, count, values);
    return payload;
}

std::string AndroidStreamProfileBridge::fallbackReason(jlong handle, uint64_t revision) {
    const std::shared_ptr<AndroidStreamRenderState> stream = AndroidStreamHandleRegistry::acquire(handle);
    StreamBuildProfile profile;
    return stream && stream->profile(revision, profile) ? profile.parse.fallbackReason : std::string();
}

jobject AndroidStreamProfileBridge::buildMetrics(JNIEnv* env, jlong handle, uint64_t revision) {
#if MARKLINE_DEBUG_DIAGNOSTICS
    const auto stream = AndroidStreamHandleRegistry::acquire(handle);
    StreamBuildProfile profile;
    const auto& bindings = JNIRuntime::bindings().map;
    JniScopedLocalRef<jobject> map(env, env->NewObject(bindings.type, bindings.construct));
    if (!map.get()) return nullptr;
    if (stream && stream->profile(revision, profile)) {
        const JNIMapWriter writer(env, map.get());
        for (const auto& entry : profile.metrics.values()) writer.putLong(entry.first, static_cast<jlong>(entry.second));
    }
    return map.release();
#else
    (void)env; (void)handle; (void)revision;
    return nullptr;
#endif
}
} // namespace md
