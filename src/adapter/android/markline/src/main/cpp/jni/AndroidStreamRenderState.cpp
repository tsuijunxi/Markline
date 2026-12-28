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
#include "RenderDocument.h"
#include "SyntaxTree.h"
#include "jni_helper.h"

namespace md {

AndroidStreamRenderState::AndroidStreamRenderState(std::shared_ptr<MLBuildParam> buildParam, std::shared_ptr<MLCustomViewGenerator> customViewGenerator, bool renderObjectReuseEnabled, std::shared_ptr<const MarkdownLayoutStyle> style, bool preparesPlayback)
    : preparesPlayback_(preparesPlayback) {
    const std::shared_ptr<RenderDocumentBuilder> builder = AndroidRenderDocumentBuilderFactory::create(buildParam, customViewGenerator, std::string(), style);
    StreamDocumentBuildContext::RuntimeFactory runtimeFactory = [buildParam] { return AndroidRenderDocumentBuilderFactory::createParagraphLayoutRuntime(buildParam); };
    StreamDocumentBuildContext::ParseErrorHandler parseErrorHandler = [](const std::string& content, const std::string& message) { JNIValueBridge::reportParseError(content, message); };
    if (builder) buildContext_ = std::make_shared<StreamDocumentBuildContext>(builder, builder->paragraphLayoutRuntime(), std::move(runtimeFactory), std::move(parseErrorHandler), renderObjectReuseEnabled, preparesPlayback);
}

StreamRenderRequest AndroidStreamRenderState::append(const std::string& chunk) { return session_.append(chunk); }
StreamRenderRequest AndroidStreamRenderState::replace(const std::string& content) { return session_.replace(content); }
StreamRenderRequest AndroidStreamRenderState::finish() { return session_.finish(); }

StreamRenderResult AndroidStreamRenderState::render(uint64_t revision) {
#if defined(DEBUG) && DEBUG
    lastProfileReady_ = false;
#endif
    const StreamRenderRequest request = session_.latestRequest(revision);
    if (!request.valid()) return StreamRenderResult(StreamRenderStatus::Stale, revision, false, {});
    StreamPreparedDocument prepared;
#if defined(DEBUG) && DEBUG
    diagnostics::StreamWorkMetrics work;
    diagnostics::StreamWorkCapture capture(&work);
    lastSampleWork_ = {};
#endif
    StreamRenderResult result = session_.render(request, [this, &prepared, &request](const std::string& content, uint64_t currentRevision) {
        if (!buildContext_) return std::shared_ptr<RenderDocument>();
#if defined(DEBUG) && DEBUG
        ++lastSampleWork_.buildCount;
#endif
        prepared = buildContext_->prepare(content, currentRevision, session_);
        // commit() retains the original tree for incremental builds. A buffered
        // player can still be showing the preceding publication after that
        // commit. Share its snapshot without pinning a second layout root.
        if ((preparesPlayback_ || request.finalUpdate()) && prepared.document)
            return prepared.document->displayCopy();
        return prepared.document;
    });
    if (result.published() && buildContext_) {
        if (request.finalUpdate()) {
            // Do not pin the previous layout, AST, or runtime caches in a finished stream.
            buildContext_.reset();
#if defined(MARKLINE_LAZY_GRAMMARS) && MARKLINE_LAZY_GRAMMARS
            adapters::clearThreadSyntaxTrees();
#endif
        } else {
            buildContext_->commit(prepared);
        }
        session_.recordBuildDuration(result.revision(), prepared.profile.totalNanoseconds);
    }
    bool hasWork = prepared.document != nullptr;
#if defined(DEBUG) && DEBUG
    hasWork = hasWork || lastSampleWork_.buildCount != 0;
    lastSampleWork_.stages = work;
    lastSampleWork_.publishedCount = result.published() ? 1 : 0;
    lastSampleWork_.buildNanoseconds = prepared.profile.totalNanoseconds;
#endif
    if (hasWork) {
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

#if defined(DEBUG) && DEBUG
const AndroidStreamSampleWork* AndroidStreamRenderState::sampleWork(uint64_t revision) const {
    return lastProfileReady_ && lastProfileRevision_ == revision ? &lastSampleWork_ : nullptr;
}
#endif

void AndroidStreamRenderState::cancel() { session_.cancel(); }
uint64_t AndroidStreamRenderState::revision() const { return session_.revision(); }
std::string AndroidStreamRenderState::content() const { return session_.content(); }
bool AndroidStreamRenderState::closed() const { return session_.closed(); }
bool AndroidStreamRenderState::isPublishedRevision(uint64_t revision) const { return session_.isPublishedRevision(revision); }
unsigned int AndroidStreamRenderState::recommendedCoalescingDelayMilliseconds() const { return session_.recommendedCoalescingDelayMilliseconds(); }

} // namespace md
