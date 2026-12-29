//
//  StreamRenderSession.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "StreamRenderSession.h"
#include <stdexcept>
#include "DiagnosticTimer.h"
#include "DiagnosticTrace.h"

#include "RenderDocument.h"

#include <chrono>
#include <algorithm>

namespace md {
namespace {
uint64_t schedulingTime() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
}

bool StreamRenderSession::configureScheduling(StreamBuildSchedulingOptions options) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (revision_ != 0) return false;
    scheduler_ = StreamBuildScheduler(options);
    return true;
}

StreamBuildDecision StreamRenderSession::nextBuildDecision() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return scheduler_.decide(!cancelled_ && revision_ > lastStartedRevision_, schedulingTime());
}

void StreamRenderSession::setBuildDemand(bool demand) {
    std::lock_guard<std::mutex> lock(mutex_);
    scheduler_.setDemand(demand);
}

void StreamRenderSession::Source::append(const std::string& value) {
    if (value.size() > tail.max_size() - bytes) throw std::length_error("stream source too large");
    if (tail.size() + value.size() < 4096) {
        tail.append(value);
    } else {
        auto page = std::make_shared<std::string>();
        page->reserve(tail.size() + value.size());
        page->append(tail);
        page->append(value);
        sealed.push_back(std::move(page));
        tail.clear();
    }
    bytes += value.size();
}

std::string StreamRenderSession::Source::materialize() && {
    if (sealed.empty()) return std::move(tail);
    std::string result;
    result.reserve(bytes);
    for (const auto& page : sealed) result.append(*page);
    result.append(tail);
    return result;
}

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
        Source replacement;
        replacement.append(value);
        content_ = std::move(replacement);
        invalidatedRevision_ = revision_;
    }
    latestKind_ = kind;
    scheduler_.inputChanged(kind == StreamUpdateKind::Replace, finalUpdate);
    ++revision_;
    if (finalUpdate) closed_ = true;
    return StreamRenderRequest(revision_, kind, finalUpdate);
}

StreamRenderRequest StreamRenderSession::latestRequest(uint64_t revision) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (revision == 0 || revision != revision_) return {};
    return StreamRenderRequest(revision_, latestKind_, closed_);
}

StreamRenderResult StreamRenderSession::render(const StreamRenderRequest& request, const BuildFunction& build) {
    if (!request.valid() || !build) {
        std::lock_guard<std::mutex> lock(mutex_);
        const StreamRenderStatus status = closed_ ? StreamRenderStatus::Closed : StreamRenderStatus::InvalidRequest;
        return StreamRenderResult(status, request.revision(), request.finalUpdate(), {});
    }
    Source content;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (request.revision() != revision_) {
            diagnostics::streamPublication(request.revision(), "STALE_BEFORE_BUILD");
            return StreamRenderResult(StreamRenderStatus::Stale, request.revision(), request.finalUpdate(), {});
        }
        lastStartedRevision_ = request.revision();
        scheduler_.started(schedulingTime());
        content = content_;
    }
    std::shared_ptr<RenderDocument> document;
    // Scheduling uses this duration in Release too; it is not a profiling sample.
    const auto buildStart = std::chrono::steady_clock::now();
    try {
        document = build(std::move(content).materialize(), request.revision());
    } catch (...) {
        std::lock_guard<std::mutex> lock(mutex_);
        lastBuildNanoseconds_ = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - buildStart).count());
        const StreamRenderStatus status = request.revision() == revision_ ? StreamRenderStatus::BuildFailed : StreamRenderStatus::Stale;
        diagnostics::streamPublication(request.revision(), status == StreamRenderStatus::BuildFailed ? "BUILD_EXCEPTION" : "STALE_DURING_EXCEPTION");
        return StreamRenderResult(status, request.revision(), request.finalUpdate(), {});
    }
    const uint64_t buildNanoseconds = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - buildStart).count());
    if (!document) {
        std::lock_guard<std::mutex> lock(mutex_);
        lastBuildNanoseconds_ = buildNanoseconds;
        const StreamRenderStatus status = request.revision() == revision_ ? StreamRenderStatus::BuildFailed : StreamRenderStatus::Stale;
        diagnostics::streamPublication(request.revision(), status == StreamRenderStatus::BuildFailed ? "BUILD_FAILED" : "STALE_DURING_BUILD");
        return StreamRenderResult(status, request.revision(), request.finalUpdate(), {});
    }
    std::lock_guard<std::mutex> lock(mutex_);
    lastBuildNanoseconds_ = buildNanoseconds;
    // Appends preserve the built prefix; replacement and cancellation invalidate it.
    if (request.revision() <= invalidatedRevision_ || request.revision() <= publishedRevision_) {
        diagnostics::streamPublication(request.revision(), "STALE_AFTER_BUILD");
        return StreamRenderResult(StreamRenderStatus::Stale, request.revision(), request.finalUpdate(), {});
    }
    publishedDocument_ = document;
    publishedRevision_ = request.revision();
    scheduler_.published();
    diagnostics::streamPublication(request.revision(), "PUBLISHED");
    return StreamRenderResult(StreamRenderStatus::Published, request.revision(), request.finalUpdate(), std::move(document));
}

void StreamRenderSession::cancel() {
    std::lock_guard<std::mutex> lock(mutex_);
    ++revision_;
    invalidatedRevision_ = revision_;
    closed_ = true;
    cancelled_ = true;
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
    Source snapshot;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        snapshot = content_;
    }
    return std::move(snapshot).materialize();
}

size_t StreamRenderSession::contentSize() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return content_.bytes;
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
