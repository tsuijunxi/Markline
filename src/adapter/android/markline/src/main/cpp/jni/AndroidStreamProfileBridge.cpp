//
//  AndroidStreamProfileBridge.cpp
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidStreamProfileBridge.h"
#include "AndroidStreamHandleRegistry.h"
#include "jni_def.h"
#include "jni_helper.h"
#include "JniScopedResource.h"

namespace md {
jlongArray AndroidStreamProfileBridge::renderPayload(JNIEnv* env, StreamRenderStatus status, const StreamRenderResult& result, jlong documentHandle, const StreamBuildProfile& profile, bool hasProfile) {
    jlong values[] = {static_cast<jlong>(status), static_cast<jlong>(result.revision()), result.finalUpdate() ? 1L : 0L, documentHandle,
        hasProfile ? 1L : 0L, static_cast<jlong>(profile.parse.mode), static_cast<jlong>(profile.parse.inputBytes),
        static_cast<jlong>(profile.parse.parsedBytes), static_cast<jlong>(profile.parse.blockCount),
        static_cast<jlong>(profile.parse.reusedAstBlockCount), static_cast<jlong>(profile.reusedRenderObjectBlockCount),
        0, 0,
        static_cast<jlong>(profile.totalNanoseconds), profile.renderObjectReuseEnabled ? 1L : 0L,
        0, 0,
        0, 0,
        0,
        0, 0, 0, 0, 0, 0,
        0, 0, 0,
        static_cast<jlong>(profile.prepareNanoseconds), static_cast<jlong>(profile.baselineCommitNanoseconds)};
#if defined(DEBUG) && DEBUG
    values[11] = static_cast<jlong>(profile.parse.parseNanoseconds);
    values[26] = static_cast<jlong>(profile.parse.parserNanoseconds);
    values[27] = static_cast<jlong>(profile.parse.astCloneNanoseconds);
    values[28] = static_cast<jlong>(profile.parse.snapshotNanoseconds);
    values[12] = static_cast<jlong>(profile.layoutNanoseconds);
    values[15] = static_cast<jlong>(profile.reuseCheckNanoseconds);
    values[16] = static_cast<jlong>(profile.cloneNanoseconds);
    values[17] = static_cast<jlong>(profile.renderObjectBuildNanoseconds);
    values[18] = static_cast<jlong>(profile.measureLayoutNanoseconds);
    values[19] = static_cast<jlong>(profile.publicationNanoseconds);
    values[20] = static_cast<jlong>(profile.layoutSetupNanoseconds);
    values[21] = static_cast<jlong>(profile.measureNanoseconds);
    values[22] = static_cast<jlong>(profile.placementNanoseconds);
    values[23] = static_cast<jlong>(profile.nodeIdentityNanoseconds);
    values[24] = static_cast<jlong>(profile.fragmentProjectionNanoseconds);
    values[25] = static_cast<jlong>(profile.interactionIndexNanoseconds);
#endif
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
#if defined(DEBUG) && DEBUG
    const auto stream = AndroidStreamHandleRegistry::acquire(handle);
    StreamBuildProfile profile;
    const auto& bindings = JNIRuntime::bindings().map;
    JniScopedLocalRef<jobject> map(env, env->NewObject(bindings.type, bindings.construct));
    if (!map.get()) return nullptr;
    if (stream && stream->profile(revision, profile)) {
        const JNIMapWriter writer(env, map.get());
        for (const auto& entry : profile.metrics.values()) writer.putLong(entry.first, static_cast<jlong>(entry.second));
        if (const auto* work = stream->sampleWork(revision)) {
            writer.putLong("sampleBuildCount", work->buildCount);
            writer.putLong("sampleCorePublishedCount", work->publishedCount);
            writer.putLong("sampleBuildNanoseconds", work->buildNanoseconds);
            const char* counts[] = {"sampleParseCount", "sampleLayoutCount", "samplePublishCount"};
            const char* times[] = {"sampleParseNanoseconds", "sampleLayoutNanoseconds", "samplePublishNanoseconds"};
            for (size_t i = 0; i < 3; ++i) {
                writer.putLong(counts[i], work->stages.stages[i].count);
                writer.putLong(times[i], work->stages.stages[i].nanoseconds);
            }
        }
    }
    return map.release();
#else
    (void)env; (void)handle; (void)revision;
    return nullptr;
#endif
}
} // namespace md
