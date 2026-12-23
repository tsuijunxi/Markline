//
//  DiagnosticTrace.h
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#if (defined(DEBUG) && DEBUG) || (defined(MARKLINE_ENABLE_STREAM_PROFILING) && MARKLINE_ENABLE_STREAM_PROFILING)
#define MARKLINE_STREAM_PROFILING_ENABLED 1
#include <chrono>
#else
#define MARKLINE_STREAM_PROFILING_ENABLED 0
#endif

#if defined(DEBUG) && DEBUG
#include "DiagnosticTimer.h"
#endif

namespace md {
struct StreamBuildProfile;

namespace diagnostics {
// Verbose tracing is off by default. Toggle at runtime in Debug, without build flags.
// Thread-safe; Release always reports false and ignores requests to enable tracing.
#if defined(DEBUG) && DEBUG
void setLoggingEnabled(bool enabled);
bool loggingEnabled();
void streamBuild(uint64_t revision, const StreamBuildProfile& profile, bool ready, bool current);
void streamCommit(uint64_t revision, const StreamBuildProfile& profile);
void streamPublication(uint64_t revision, const char* status);
void astReuseRejected(const std::string& reason);
void renderPlanRejected(const std::string& reason);
#else
inline void setLoggingEnabled(bool) {}
inline bool loggingEnabled() { return false; }
inline void streamBuild(uint64_t, const StreamBuildProfile&, bool, bool) {}
inline void streamCommit(uint64_t, const StreamBuildProfile&) {}
inline void streamPublication(uint64_t, const char*) {}
inline void astReuseRejected(const std::string&) {}
inline void renderPlanRejected(const std::string&) {}
#endif
// Per-worker capture, enabled only by the private sample observer. Counts actual
// executions, including work whose update becomes stale before main-thread delivery.
#if MARKLINE_STREAM_PROFILING_ENABLED
enum class StreamWorkStage { Parse, Layout, Publish, PlaybackCollect, PlaybackRows, PlaybackAssign, PlaybackGraphemes, PlaybackEmit, Count };
struct StreamWorkSample { uint64_t count = 0; uint64_t nanoseconds = 0; uint64_t cpuNanoseconds = 0; };
struct StreamWorkMetrics { StreamWorkSample stages[static_cast<unsigned>(StreamWorkStage::Count)]; };
class StreamWorkCapture final {
public:
    explicit StreamWorkCapture(StreamWorkMetrics* metrics);
    ~StreamWorkCapture();
    StreamWorkCapture(const StreamWorkCapture&) = delete;
    StreamWorkCapture& operator=(const StreamWorkCapture&) = delete;
private:
    StreamWorkMetrics* previous_;
};
class StreamWorkScope final {
public:
    explicit StreamWorkScope(StreamWorkStage stage);
    ~StreamWorkScope();
    void finish();
    StreamWorkScope(const StreamWorkScope&) = delete;
    StreamWorkScope& operator=(const StreamWorkScope&) = delete;
private:
    StreamWorkSample* sample_;
    std::chrono::steady_clock::time_point start_;
    uint64_t startCpu_ = 0;
};
#endif

// All code-block trace timing and counting lives outside the node builder.
class CodeBlockTrace final {
public:
#if defined(DEBUG) && DEBUG
    void highlighted();
    void lineCompleted();
    void finish(const std::string& language, size_t bytes, size_t tokens) const;
private:
    const bool enabled_ = loggingEnabled();
    DiagnosticTimer buildTimer_{enabled_};
    DiagnosticTimer highlightTimer_{enabled_};
    uint64_t highlightNanoseconds_ = 0;
    size_t lines_ = 0;
#else
    void highlighted() {}
    void lineCompleted() {}
    void finish(const std::string&, size_t, size_t) const {}
#endif
};
} // namespace diagnostics
} // namespace md
