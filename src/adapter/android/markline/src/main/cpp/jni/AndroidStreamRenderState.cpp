//
//  AndroidStreamRenderState.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidStreamRenderState.h"

#include "AndroidRenderDocumentBuilderFactory.h"
#include "RenderDocumentBuilder.h"
#include "jni_helper.h"

namespace md {

AndroidStreamRenderState::AndroidStreamRenderState(std::shared_ptr<MLBuildParam> buildParam, std::shared_ptr<MLCustomViewGenerator> customViewGenerator, bool renderObjectReuseEnabled, std::shared_ptr<const MarkdownLayoutStyle> style, bool preparesPlayback) {
    const std::shared_ptr<RenderDocumentBuilder> builder = AndroidRenderDocumentBuilderFactory::create(buildParam, customViewGenerator, std::string(), style);
    StreamDocumentBuildContext::RuntimeFactory runtimeFactory = [buildParam] { return AndroidRenderDocumentBuilderFactory::createParagraphLayoutRuntime(buildParam); };
    StreamDocumentBuildContext::ParseErrorHandler parseErrorHandler = [](const std::string& content, const std::string& message) { JNIValueBridge::reportParseError(content, message); };
    if (builder) buildContext_ = std::make_shared<StreamDocumentBuildContext>(builder, builder->paragraphLayoutRuntime(), std::move(runtimeFactory), std::move(parseErrorHandler), renderObjectReuseEnabled, preparesPlayback);
}

StreamRenderRequest AndroidStreamRenderState::append(const std::string& chunk) { return session_.append(chunk); }
StreamRenderRequest AndroidStreamRenderState::replace(const std::string& content) { return session_.replace(content); }
StreamRenderRequest AndroidStreamRenderState::finish() { return session_.finish(); }

StreamRenderResult AndroidStreamRenderState::render(uint64_t revision) {
    const StreamRenderRequest request = session_.latestRequest(revision);
    if (!request.valid()) return StreamRenderResult(StreamRenderStatus::Stale, revision, false, {});
    StreamPreparedDocument prepared;
    StreamRenderResult result = session_.render(request, [this, &prepared](const std::string& content, uint64_t currentRevision) {
        if (!buildContext_) return std::shared_ptr<RenderDocument>();
        prepared = buildContext_->prepare(content, currentRevision, session_);
        return prepared.document;
    });
    if (result.published() && buildContext_) {
        buildContext_->commit(prepared);
        session_.recordBuildDuration(result.revision(), prepared.profile.totalNanoseconds);
    }
    if (prepared.document) {
        lastProfile_ = prepared.profile;
        lastProfileRevision_ = revision;
        lastProfileReady_ = true;
    }
    return result;
}

bool AndroidStreamRenderState::profile(uint64_t revision, StreamBuildProfile& profile) const {
    if (!lastProfileReady_ || lastProfileRevision_ != revision) return false;
    profile = lastProfile_;
    return true;
}

void AndroidStreamRenderState::cancel() { session_.cancel(); }
uint64_t AndroidStreamRenderState::revision() const { return session_.revision(); }
std::string AndroidStreamRenderState::content() const { return session_.content(); }
bool AndroidStreamRenderState::closed() const { return session_.closed(); }
bool AndroidStreamRenderState::isPublishedRevision(uint64_t revision) const { return session_.isPublishedRevision(revision); }
unsigned int AndroidStreamRenderState::recommendedCoalescingDelayMilliseconds() const { return session_.recommendedCoalescingDelayMilliseconds(); }

} // namespace md
