//
//  StreamBuildScheduler.h
//  Markline
//
//  Created by tsuijunxi on 12/15/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <algorithm>
#include <cstdint>

namespace md {

// Adaptive preserves the original adapter scheduling. The other policies merge
// work before selecting a revision; playback demand never controls ingestion.
enum class StreamBuildSchedulingPolicy { Adaptive, Coalesced, PlaybackBuffered };
enum class StreamBuildDecisionKind { Idle, Ready, Wait, DemandBlocked };
struct StreamBuildSchedulingOptions {
    StreamBuildSchedulingPolicy policy = StreamBuildSchedulingPolicy::Adaptive;
    uint32_t intervalMilliseconds = 80;
};
struct StreamBuildDecision {
    StreamBuildDecisionKind kind = StreamBuildDecisionKind::Idle;
    uint32_t delayMilliseconds = 0;
};

// Caller serializes access. Time is supplied by the host, permitting deterministic
// tests and keeping this policy independent of threads, native views and clocks.
class StreamBuildScheduler final {
public:
    explicit StreamBuildScheduler(StreamBuildSchedulingOptions options = {}) : options_(options) {
        options_.intervalMilliseconds = std::min<uint32_t>(1000, options_.intervalMilliseconds);
    }
    const StreamBuildSchedulingOptions& options() const { return options_; }
    void inputChanged(bool replacing, bool finishing) {
        if (replacing) published_ = false;
        if (replacing || finishing) urgent_ = true;
    }
    void setDemand(bool demand) { demand_ = demand; }
    void started(uint64_t nowMilliseconds) {
        started_ = true;
        lastStartMilliseconds_ = nowMilliseconds;
        urgent_ = false;
    }
    void published() { published_ = true; }
    StreamBuildDecision decide(bool pending, uint64_t nowMilliseconds) const {
        if (!pending) return {};
        if (options_.policy == StreamBuildSchedulingPolicy::Adaptive || !published_ || urgent_)
            return {StreamBuildDecisionKind::Ready, 0};
        if (options_.policy == StreamBuildSchedulingPolicy::PlaybackBuffered)
            return {demand_ ? StreamBuildDecisionKind::Ready : StreamBuildDecisionKind::DemandBlocked, 0};
        const uint64_t elapsed = nowMilliseconds >= lastStartMilliseconds_ ? nowMilliseconds - lastStartMilliseconds_ : 0;
        if (started_ && elapsed < options_.intervalMilliseconds)
            return {StreamBuildDecisionKind::Wait, static_cast<uint32_t>(options_.intervalMilliseconds - elapsed)};
        return {StreamBuildDecisionKind::Ready, 0};
    }
private:
    StreamBuildSchedulingOptions options_;
    uint64_t lastStartMilliseconds_ = 0;
    bool started_ = false;
    bool published_ = false;
    bool urgent_ = false;
    bool demand_ = true;
};

} // namespace md
