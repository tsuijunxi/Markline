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
#include "AndroidStreamProfileBridge.h"
#include "RenderDocument.h"

#include <jni.h>

namespace md {

class AndroidStreamJniBridge final {
public:
    static jlong create(jobject param, jlong generatorHandle, bool renderObjectReuseEnabled, int policy, bool preparesPlayback) {
        const std::shared_ptr<MLBuildParam> buildParam = JNIValueBridge::buildParam(param);
        const auto style = JNIValueBridge::layoutStyle(param);
        const std::shared_ptr<MLCustomViewGenerator> generator = AndroidCustomGeneratorHandleRegistry::acquire(generatorHandle);
        if (!buildParam || !generator || !style) return 0L;
        auto stream = std::make_shared<AndroidStreamRenderState>(buildParam, generator, renderObjectReuseEnabled, style, preparesPlayback);
        if (policy < 0 || policy > 2) return 0L;
        stream->configureScheduling({static_cast<StreamBuildSchedulingPolicy>(policy), 80});
        return AndroidStreamHandleRegistry::insert(std::move(stream));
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
        jlongArray payload = AndroidStreamProfileBridge::renderPayload(env, status, result, documentHandle, profile, hasProfile);
        if ((!payload || env->ExceptionCheck()) && documentHandle != 0L) AndroidDocumentHandleRegistry::remove(documentHandle);
        return payload;
    }


};

} // namespace md

extern "C" JNIEXPORT jlong JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nCreate(JNIEnv*, jobject, jobject param, jlong generatorHandle, jboolean renderObjectReuseEnabled, jint policy, jboolean preparesPlayback) {
    return md::AndroidStreamJniBridge::create(param, generatorHandle, renderObjectReuseEnabled == JNI_TRUE, policy, preparesPlayback == JNI_TRUE);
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
    return md::JNIValueBridge::toJavaString(env, md::AndroidStreamProfileBridge::fallbackReason(handle, static_cast<uint64_t>(revision)));
}
extern "C" JNIEXPORT jobject JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nBuildMetrics(JNIEnv* env, jobject, jlong handle, jlong revision) {
    return md::AndroidStreamProfileBridge::buildMetrics(env, handle, static_cast<uint64_t>(revision));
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
    const auto publication = document ? document->presentationSnapshot() : nullptr;
    const std::string emptySource;
    return md::JNIValueBridge::toJavaString(env, publication ? publication->sourceContent : emptySource);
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

// Private JNI decision encoding: ready=0, timed wait=positive ms, demand blocked=-1, idle=-2.
extern "C" JNIEXPORT jint JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nNextBuildDelay(JNIEnv*, jobject, jlong handle) {
    const auto stream = md::AndroidStreamHandleRegistry::acquire(handle);
    if (!stream) return -2;
    const auto d = stream->nextBuildDecision();
    switch (d.kind) {
        case md::StreamBuildDecisionKind::Ready: return 0;
        case md::StreamBuildDecisionKind::Wait: return static_cast<jint>(d.delayMilliseconds);
        case md::StreamBuildDecisionKind::DemandBlocked: return -1;
        case md::StreamBuildDecisionKind::Idle: return -2;
    }
    return -2;
}
extern "C" JNIEXPORT void JNICALL Java_com_tsuijunxi_markline_api_MarklineStream_nSetBuildDemand(JNIEnv*, jobject, jlong handle, jboolean needed) {
    const auto stream = md::AndroidStreamHandleRegistry::acquire(handle);
    if (stream) stream->setBuildDemand(needed == JNI_TRUE);
}
