//
//  AndroidStreamRenderState.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "StreamRenderSession.h"
#include "StreamDocumentBuildContext.h"

#include <memory>
#include <string>

namespace md {

class MLBuildParam;
class MLCustomViewGenerator;
struct MarkdownLayoutStyle;

class AndroidStreamRenderState final {
public:
    AndroidStreamRenderState(std::shared_ptr<MLBuildParam> buildParam, std::shared_ptr<MLCustomViewGenerator> customViewGenerator, bool renderObjectReuseEnabled = true, std::shared_ptr<const MarkdownLayoutStyle> style = {}, bool preparesPlayback = false);

    bool configureScheduling(StreamBuildSchedulingOptions options) { return session_.configureScheduling(options); }
    StreamBuildDecision nextBuildDecision() const { return session_.nextBuildDecision(); }
    void setBuildDemand(bool needed) { session_.setBuildDemand(needed); }

    StreamRenderRequest append(const std::string& chunk);
    StreamRenderRequest replace(const std::string& content);
    StreamRenderRequest finish();
    StreamRenderResult render(uint64_t revision);
    bool profile(uint64_t revision, StreamBuildProfile& profile) const;
    void cancel();
    uint64_t revision() const;
    std::string content() const;
    bool closed() const;
    bool isPublishedRevision(uint64_t revision) const;
    unsigned int recommendedCoalescingDelayMilliseconds() const;

private:
    std::shared_ptr<StreamDocumentBuildContext> buildContext_;
    StreamRenderSession session_;
    StreamBuildProfile lastProfile_;
    uint64_t lastProfileRevision_ = 0;
    bool lastProfileReady_ = false;
};

} // namespace md
