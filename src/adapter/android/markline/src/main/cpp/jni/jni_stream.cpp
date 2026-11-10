//
//  jni_stream.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidCustomGeneratorHandleRegistry.h"
#include "AndroidDocumentHandleRegistry.h"
#include "AndroidStreamHandleRegistry.h"
#include "jni_helper.h"
#include "jni_def.h"
#include "JniScopedResource.h"
#include "RenderDocument.h"

#include <jni.h>

namespace md {

class AndroidStreamJniBridge final {
public:
    static jlong create(jobject param, jlong generatorHandle, bool renderObjectReuseEnabled) {
        const std::shared_ptr<MLBuildParam> buildParam = JNIValueBridge::buildParam(param);
        const auto style = JNIValueBridge::layoutStyle(param);
        const std::shared_ptr<MLCustomViewGenerator> generator = AndroidCustomGeneratorHandleRegistry::acquire(generatorHandle);
        if (!buildParam || !generator || !style) return 0L;
        return AndroidStreamHandleRegistry::insert(std::make_shared<AndroidStreamRenderState>(buildParam, generator, renderObjectReuseEnabled, style));
    }

    static jlong request(jlong handle, const std::string& value, StreamUpdateKind kind) {
        const std::shared_ptr<AndroidStreamRenderState> stream = AndroidStreamHandleRegistry::acquire(handle);
        if (!stream) return 0L;
        StreamRenderRequest request;
        if (kind == StreamUpdateKind::Append) request = stream->append(value);
        if (kind == StreamUpdateKind::Replace) request = stream->replace(value);
        if (kind == StreamUpdateKind::Finish) request = stream->finish();
        return static_cast<jlong>(request.revision());
    }

    static jlongArray render(JNIEnv* env, jlong handle, uint64_t revision) {
        const std::shared_ptr<AndroidStreamRenderState> stream = AndroidStreamHandleRegistry::acquire(handle);
        StreamRenderResult result(StreamRenderStatus::InvalidRequest, revision, false, {});
        if (stream) result = stream->render(revision);
        const jlong documentHandle = result.published() ? AndroidDocumentHandleRegistry::insert(result.document()) : 0L;
        const StreamRenderStatus status = result.published() && documentHandle == 0L ? StreamRenderStatus::BuildFailed : result.status();
        StreamBuildProfile profile;
        const bool hasProfile = stream && stream->profile(result.revision(), profile);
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
        if ((!payload || env->ExceptionCheck()) && documentHandle != 0L) AndroidDocumentHandleRegistry::remove(documentHandle);
        return payload;
    }

    static std::string fallbackReason(jlong handle, uint64_t revision) {
        const std::shared_ptr<AndroidStreamRenderState> stream = AndroidStreamHandleRegistry::acquire(handle);
        StreamBuildProfile profile;
        return stream && stream->profile(revision, profile) ? profile.parse.fallbackReason : std::string();
    }

    static jobject buildMetrics(JNIEnv* env, jlong handle, uint64_t revision) {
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
    }
};

} // namespace md

extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nCreate(JNIEnv*, jobject, jobject param, jlong generatorHandle, jboolean renderObjectReuseEnabled) {
    return md::AndroidStreamJniBridge::create(param, generatorHandle, renderObjectReuseEnabled == JNI_TRUE);
}
extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nAppend(JNIEnv* env, jobject, jlong handle, jstring chunk) {
    return md::AndroidStreamJniBridge::request(handle, md::JNIValueBridge::toString(env, chunk), md::StreamUpdateKind::Append);
}
extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nReplace(JNIEnv* env, jobject, jlong handle, jstring content) {
    return md::AndroidStreamJniBridge::request(handle, md::JNIValueBridge::toString(env, content), md::StreamUpdateKind::Replace);
}
extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nFinish(JNIEnv*, jobject, jlong handle) {
    return md::AndroidStreamJniBridge::request(handle, std::string(), md::StreamUpdateKind::Finish);
}
extern "C" JNIEXPORT jlongArray JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nRender(JNIEnv* env, jobject, jlong handle, jlong revision) {
    return md::AndroidStreamJniBridge::render(env, handle, static_cast<uint64_t>(revision));
}
extern "C" JNIEXPORT jstring JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nFallbackReason(JNIEnv* env, jobject, jlong handle, jlong revision) {
    return md::JNIValueBridge::toJavaString(env, md::AndroidStreamJniBridge::fallbackReason(handle, static_cast<uint64_t>(revision)));
}
extern "C" JNIEXPORT jobject JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nBuildMetrics(JNIEnv* env, jobject, jlong handle, jlong revision) {
    return md::AndroidStreamJniBridge::buildMetrics(env, handle, static_cast<uint64_t>(revision));
}
extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nRevision(JNIEnv*, jobject, jlong handle) {
    const std::shared_ptr<md::AndroidStreamRenderState> stream = md::AndroidStreamHandleRegistry::acquire(handle);
    return stream ? static_cast<jlong>(stream->revision()) : 0L;
}
extern "C" JNIEXPORT jboolean JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nIsPublishedRevision(JNIEnv*, jobject, jlong handle, jlong revision) {
    const auto stream = md::AndroidStreamHandleRegistry::acquire(handle);
    return stream && stream->isPublishedRevision(static_cast<uint64_t>(revision)) ? JNI_TRUE : JNI_FALSE;
}
extern "C" JNIEXPORT jstring JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nContent(JNIEnv* env, jobject, jlong handle) {
    const std::shared_ptr<md::AndroidStreamRenderState> stream = md::AndroidStreamHandleRegistry::acquire(handle);
    return md::JNIValueBridge::toJavaString(env, stream ? stream->content() : std::string());
}
extern "C" JNIEXPORT jboolean JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nClosed(JNIEnv*, jobject, jlong handle) {
    const std::shared_ptr<md::AndroidStreamRenderState> stream = md::AndroidStreamHandleRegistry::acquire(handle);
    return stream && stream->closed() ? JNI_TRUE : JNI_FALSE;
}
extern "C" JNIEXPORT jstring JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nDocumentContent(JNIEnv* env, jobject, jlong handle) {
    const auto document = md::AndroidDocumentHandleRegistry::acquire(handle);
    return md::JNIValueBridge::toJavaString(env, document ? document->getSourceContent() : std::string());
}
extern "C" JNIEXPORT jint JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nRecommendedCoalescingDelayMilliseconds(JNIEnv*, jobject, jlong handle) {
    const std::shared_ptr<md::AndroidStreamRenderState> stream = md::AndroidStreamHandleRegistry::acquire(handle);
    return stream ? static_cast<jint>(stream->recommendedCoalescingDelayMilliseconds()) : 0;
}
extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nCancel(JNIEnv*, jobject, jlong handle) {
    const std::shared_ptr<md::AndroidStreamRenderState> stream = md::AndroidStreamHandleRegistry::acquire(handle);
    if (stream) stream->cancel();
}
extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nFinalize(JNIEnv*, jobject, jlong handle) {
    md::AndroidStreamHandleRegistry::remove(handle);
}
