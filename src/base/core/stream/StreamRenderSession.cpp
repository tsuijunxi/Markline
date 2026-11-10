//
//  StreamRenderSession.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "StreamRenderSession.h"
#include "DiagnosticTimer.h"

#include "RenderDocument.h"

#include <cstdio>
#include <chrono>
#include <algorithm>

namespace md {
namespace {

class StreamPublicationTrace final {
public:
    static void write(uint64_t revision, const char* status) {
#if MARKLINE_DEBUG_DIAGNOSTICS && defined(MARKLINE_ENABLE_DIAGNOSTIC_LOGS) && MARKLINE_ENABLE_DIAGNOSTIC_LOGS
        std::fprintf(stderr, "[MarklineStream] rev=%llu result=%s\n", static_cast<unsigned long long>(revision), status);
        std::fflush(stderr);
#else
        (void)revision;
        (void)status;
#endif
    }
};

} // namespace

StreamRenderRequest StreamRenderSession::append(const std::string& chunk) {
    return update(StreamUpdateKind::Append, chunk, false);
}

StreamRenderRequest StreamRenderSession::replace(const std::string& content) {
    return update(StreamUpdateKind::Replace, content, false);
}

StreamRenderRequest StreamRenderSession::finish() {
    return update(StreamUpdateKind::Finish, std::string(), true);
}

StreamRenderRequest StreamRenderSession::update(StreamUpdateKind kind, const std::string& value, bool finalUpdate) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (closed_) return {};
    if (kind == StreamUpdateKind::Append) content_.append(value);
    if (kind == StreamUpdateKind::Replace) {
        content_ = value;
        invalidatedRevision_ = revision_;
    }
    ++revision_;
    if (finalUpdate) closed_ = true;
    return StreamRenderRequest(revision_, kind, finalUpdate);
}

StreamRenderRequest StreamRenderSession::latestRequest(uint64_t revision) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (revision == 0 || revision != revision_) return {};
    return StreamRenderRequest(revision_, closed_ ? StreamUpdateKind::Finish : StreamUpdateKind::Replace, closed_);
}

StreamRenderResult StreamRenderSession::render(const StreamRenderRequest& request, const BuildFunction& build) {
    if (!request.valid() || !build) {
        std::lock_guard<std::mutex> lock(mutex_);
        const StreamRenderStatus status = closed_ ? StreamRenderStatus::Closed : StreamRenderStatus::InvalidRequest;
        return StreamRenderResult(status, request.revision(), request.finalUpdate(), {});
    }
    std::string content;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (request.revision() != revision_) {
            StreamPublicationTrace::write(request.revision(), "STALE_BEFORE_BUILD");
            return StreamRenderResult(StreamRenderStatus::Stale, request.revision(), request.finalUpdate(), {});
        }
        content = content_;
    }
    std::shared_ptr<RenderDocument> document;
    // Scheduling uses this duration in Release too; it is not a profiling sample.
    const auto buildStart = std::chrono::steady_clock::now();
    try {
        document = build(content, request.revision());
    } catch (...) {
        std::lock_guard<std::mutex> lock(mutex_);
        lastBuildNanoseconds_ = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - buildStart).count());
        const StreamRenderStatus status = request.revision() == revision_ ? StreamRenderStatus::BuildFailed : StreamRenderStatus::Stale;
        StreamPublicationTrace::write(request.revision(), status == StreamRenderStatus::BuildFailed ? "BUILD_EXCEPTION" : "STALE_DURING_EXCEPTION");
        return StreamRenderResult(status, request.revision(), request.finalUpdate(), {});
    }
    const uint64_t buildNanoseconds = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - buildStart).count());
    if (!document) {
        std::lock_guard<std::mutex> lock(mutex_);
        lastBuildNanoseconds_ = buildNanoseconds;
        const StreamRenderStatus status = request.revision() == revision_ ? StreamRenderStatus::BuildFailed : StreamRenderStatus::Stale;
        StreamPublicationTrace::write(request.revision(), status == StreamRenderStatus::BuildFailed ? "BUILD_FAILED" : "STALE_DURING_BUILD");
        return StreamRenderResult(status, request.revision(), request.finalUpdate(), {});
    }
    std::lock_guard<std::mutex> lock(mutex_);
    lastBuildNanoseconds_ = buildNanoseconds;
    // Appends preserve the built prefix; replacement and cancellation invalidate it.
    if (request.revision() <= invalidatedRevision_ || request.revision() <= publishedRevision_) {
        StreamPublicationTrace::write(request.revision(), "STALE_AFTER_BUILD");
        return StreamRenderResult(StreamRenderStatus::Stale, request.revision(), request.finalUpdate(), {});
    }
    publishedDocument_ = document;
    publishedRevision_ = request.revision();
    StreamPublicationTrace::write(request.revision(), "PUBLISHED");
    return StreamRenderResult(StreamRenderStatus::Published, request.revision(), request.finalUpdate(), std::move(document));
}

void StreamRenderSession::cancel() {
    std::lock_guard<std::mutex> lock(mutex_);
    ++revision_;
    invalidatedRevision_ = revision_;
    closed_ = true;
    publishedDocument_.reset();
}

uint64_t StreamRenderSession::revision() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return revision_;
}

bool StreamRenderSession::isCurrentRevision(uint64_t revision) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return revision != 0 && revision == revision_;
}

bool StreamRenderSession::canPublishRevision(uint64_t revision) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return revision > invalidatedRevision_ && revision > publishedRevision_ && revision <= revision_;
}

bool StreamRenderSession::isPublishedRevision(uint64_t revision) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return revision != 0 && revision == publishedRevision_ && revision > invalidatedRevision_;
}

std::string StreamRenderSession::content() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return content_;
}

bool StreamRenderSession::closed() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return closed_;
}

std::shared_ptr<RenderDocument> StreamRenderSession::publishedDocument() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return publishedDocument_;
}

unsigned int StreamRenderSession::recommendedCoalescingDelayMilliseconds() const {
    std::lock_guard<std::mutex> lock(mutex_);
    const double milliseconds = static_cast<double>(lastBuildNanoseconds_) / 1000000.0;
    if (milliseconds >= 100.0) return 32;
    if (milliseconds >= 40.0) return 24;
    if (milliseconds >= 16.0) return 16;
    return 8;
}

void StreamRenderSession::recordBuildDuration(uint64_t revision, uint64_t nanoseconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (revision != 0 && revision == publishedRevision_ && revision > invalidatedRevision_) lastBuildNanoseconds_ = std::max(lastBuildNanoseconds_, nanoseconds);
}

} // namespace md
