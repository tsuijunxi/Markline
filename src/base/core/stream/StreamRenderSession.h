//
//  StreamRenderSession.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "StreamBuildScheduler.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <utility>

namespace md {

class RenderDocument;

enum class StreamUpdateKind { Append, Replace, Finish };
enum class StreamRenderStatus { Published, Stale, BuildFailed, Closed, InvalidRequest };

class StreamRenderRequest final {
public:
    StreamRenderRequest() = default;
    StreamRenderRequest(uint64_t revision, StreamUpdateKind kind, bool finalUpdate) : revision_(revision), kind_(kind), finalUpdate_(finalUpdate) {}

    uint64_t revision() const { return revision_; }
    StreamUpdateKind kind() const { return kind_; }
    bool finalUpdate() const { return finalUpdate_; }
    bool valid() const { return revision_ != 0; }

private:
    uint64_t revision_ = 0;
    StreamUpdateKind kind_ = StreamUpdateKind::Append;
    bool finalUpdate_ = false;
};

class StreamRenderResult final {
public:
    StreamRenderResult(StreamRenderStatus status, uint64_t revision, bool finalUpdate, std::shared_ptr<RenderDocument> document)
        : status_(status), revision_(revision), finalUpdate_(finalUpdate), document_(std::move(document)) {}

    StreamRenderStatus status() const { return status_; }
    uint64_t revision() const { return revision_; }
    bool finalUpdate() const { return finalUpdate_; }
    const std::shared_ptr<RenderDocument>& document() const { return document_; }
    bool published() const { return status_ == StreamRenderStatus::Published && document_ != nullptr; }

private:
    StreamRenderStatus status_ = StreamRenderStatus::InvalidRequest;
    uint64_t revision_ = 0;
    bool finalUpdate_ = false;
    std::shared_ptr<RenderDocument> document_;
};

class StreamRenderSession final {
public:
    using BuildFunction = std::function<std::shared_ptr<RenderDocument>(const std::string&, uint64_t)>;

    // Input updates, cancellation and session queries synchronize their own state.
    StreamRenderRequest append(const std::string& chunk);
    StreamRenderRequest replace(const std::string& content);
    StreamRenderRequest finish();
    StreamRenderRequest latestRequest(uint64_t revision) const;
    // The build callback runs outside the session lock; shared builders/contexts require caller serialization.
    StreamRenderResult render(const StreamRenderRequest& request, const BuildFunction& build);
    void cancel();

    // Configure before the first input. Demand gates work, never source ingestion.
    bool configureScheduling(StreamBuildSchedulingOptions options);
    StreamBuildDecision nextBuildDecision() const;
    void setBuildDemand(bool demand);

    uint64_t revision() const;
    bool isCurrentRevision(uint64_t revision) const;
    bool canPublishRevision(uint64_t revision) const;
    bool isPublishedRevision(uint64_t revision) const;
    std::string content() const;
    size_t contentSize() const;
    bool closed() const;
    std::shared_ptr<RenderDocument> publishedDocument() const;
    unsigned int recommendedCoalescingDelayMilliseconds() const;
    void recordBuildDuration(uint64_t revision, uint64_t nanoseconds);

private:
    StreamRenderRequest update(StreamUpdateKind kind, const std::string& value, bool finalUpdate);

    mutable std::mutex mutex_;
    uint64_t revision_ = 0;
    uint64_t invalidatedRevision_ = 0;
    uint64_t publishedRevision_ = 0;
    // Snapshot copies share sealed chunks. Only a short, unpublished tail
    // is copied while holding the session lock. Byte boundaries may be UTF-8
    // interiors; concatenate before exposing text to the parser.
    struct Source {
        std::vector<std::shared_ptr<const std::string>> sealed;
        std::string tail;
        size_t bytes = 0;
        void append(const std::string& value);
        std::string materialize() &&;
    };
    Source content_;
    bool closed_ = false;
    bool cancelled_ = false;
    StreamUpdateKind latestKind_ = StreamUpdateKind::Append;
    uint64_t lastStartedRevision_ = 0;
    StreamBuildScheduler scheduler_;
    std::shared_ptr<RenderDocument> publishedDocument_;
    uint64_t lastBuildNanoseconds_ = 0;
};

} // namespace md
