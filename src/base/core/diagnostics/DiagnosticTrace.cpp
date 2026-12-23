//
//  DiagnosticTrace.cpp
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "DiagnosticTrace.h"

#if MARKLINE_STREAM_PROFILING_ENABLED
#include <time.h>
namespace md { namespace diagnostics {
namespace {
thread_local StreamWorkMetrics* activeStreamWork = nullptr;
uint64_t threadCpuNanoseconds() {
#if defined(CLOCK_THREAD_CPUTIME_ID)
    struct timespec value{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &value) == 0)
        return static_cast<uint64_t>(value.tv_sec) * 1000000000ull + value.tv_nsec;
#endif
    return 0;
}
}
StreamWorkCapture::StreamWorkCapture(StreamWorkMetrics* metrics) : previous_(activeStreamWork) { activeStreamWork = metrics; }
StreamWorkCapture::~StreamWorkCapture() { activeStreamWork = previous_; }
StreamWorkScope::StreamWorkScope(StreamWorkStage stage)
    : sample_(activeStreamWork ? &activeStreamWork->stages[static_cast<unsigned>(stage)] : nullptr) {
    if (sample_) { ++sample_->count; start_ = std::chrono::steady_clock::now(); startCpu_ = threadCpuNanoseconds(); }
}
StreamWorkScope::~StreamWorkScope() { finish(); }
void StreamWorkScope::finish() {
    if (!sample_) return;
    const uint64_t cpu = threadCpuNanoseconds();
    if (startCpu_ && cpu >= startCpu_) sample_->cpuNanoseconds += cpu - startCpu_;
    sample_->nanoseconds += static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start_).count());
    sample_ = nullptr;
}
} }
#endif

#if defined(DEBUG) && DEBUG
#include "StreamDocumentBuildContext.h"
#include <cstdio>
#include <atomic>

namespace md {
namespace diagnostics {
namespace {
std::atomic<bool> traceEnabled{false};

double milliseconds(uint64_t nanoseconds) { return static_cast<double>(nanoseconds) / 1000000.0; }
const char* modeName(StreamParseMode mode) {
    switch (mode) {
        case StreamParseMode::Full: return "FULL";
        case StreamParseMode::Incremental: return "INCREMENTAL";
        case StreamParseMode::Reused: return "REUSED";
        case StreamParseMode::FullFallback: return "FULL_FALLBACK";
    }
    return "UNKNOWN";
}

} // namespace

void setLoggingEnabled(bool enabled) { traceEnabled.store(enabled, std::memory_order_relaxed); }
bool loggingEnabled() { return traceEnabled.load(std::memory_order_relaxed); }

void streamBuild(uint64_t revision, const StreamBuildProfile& profile, bool ready, bool current) {
    if (!loggingEnabled()) return;
    const StreamParseProfile& parse = profile.parse;
    const char* fallback = parse.fallbackReason.empty() ? "none" : parse.fallbackReason.c_str();
    std::fprintf(stderr, "[MarklineParse] rev=%llu parser=%.3fms astClone=%.3fms snapshot=%.3fms parse=%.3fms\n", static_cast<unsigned long long>(revision), milliseconds(parse.parserNanoseconds), milliseconds(parse.astCloneNanoseconds), milliseconds(parse.snapshotNanoseconds), milliseconds(parse.parseNanoseconds));
    std::fprintf(stderr, "[MarklineStream] rev=%llu bytes=%zu parse=%s parsed=%zu blocks=%zu astReuse=%zu fallback=%s parseTime=%.2fms buildLayout=%.2fms prepare=%.2fms roCache=%s roCheck=%.3fms roClone=%.3fms roBuild=%.3fms measureLayout=%.3fms publish=%.3fms roReuse=%zu ready=%d current=%d\n", static_cast<unsigned long long>(revision), parse.inputBytes, modeName(parse.mode), parse.parsedBytes, parse.blockCount, parse.reusedAstBlockCount, fallback, milliseconds(parse.parseNanoseconds), milliseconds(profile.layoutNanoseconds), milliseconds(profile.totalNanoseconds), profile.renderObjectReuseEnabled ? "on" : "off", milliseconds(profile.reuseCheckNanoseconds), milliseconds(profile.cloneNanoseconds), milliseconds(profile.renderObjectBuildNanoseconds), milliseconds(profile.measureLayoutNanoseconds), milliseconds(profile.publicationNanoseconds), profile.reusedRenderObjectBlockCount, ready ? 1 : 0, current ? 1 : 0);
    std::fprintf(stderr, "[MarklineLayout] rev=%llu setup=%.3fms measure=%.3fms place=%.3fms identity=%.3fms fragments=%.3fms index=%.3fms total=%.3fms\n", static_cast<unsigned long long>(revision), milliseconds(profile.layoutSetupNanoseconds), milliseconds(profile.measureNanoseconds), milliseconds(profile.placementNanoseconds), milliseconds(profile.nodeIdentityNanoseconds), milliseconds(profile.fragmentProjectionNanoseconds), milliseconds(profile.interactionIndexNanoseconds), milliseconds(profile.measureLayoutNanoseconds));
    std::fflush(stderr);
}

void streamCommit(uint64_t revision, const StreamBuildProfile& profile) {
    if (!loggingEnabled()) return;
    std::fprintf(stderr, "[MarklineStreamBaseline] rev=%llu commit=%.3fms total=%.3fms\n", static_cast<unsigned long long>(revision), milliseconds(profile.baselineCommitNanoseconds), milliseconds(profile.totalNanoseconds));
}

void streamPublication(uint64_t revision, const char* status) {
    if (!loggingEnabled()) return;
    std::fprintf(stderr, "[MarklineStream] rev=%llu result=%s\n", static_cast<unsigned long long>(revision), status);
    std::fflush(stderr);
}

void CodeBlockTrace::highlighted() { if (enabled_) highlightNanoseconds_ = highlightTimer_.elapsedNanoseconds(); }
void CodeBlockTrace::lineCompleted() { if (enabled_) ++lines_; }
void CodeBlockTrace::finish(const std::string& language, size_t bytes, size_t tokens) const {
    if (!enabled_ || !loggingEnabled()) return;
    std::fprintf(stderr, "[MarklineCode] language=%s bytes=%zu lines=%zu tokens=%zu highlight=%.2fms build=%.2fms\n", language.empty() ? "plain" : language.c_str(), bytes, lines_, tokens, milliseconds(highlightNanoseconds_), milliseconds(buildTimer_.elapsedNanoseconds()));
    std::fflush(stderr);
}

void astReuseRejected(const std::string& reason) {
    if (!loggingEnabled()) return;
    std::fprintf(stderr, "[MarklineStream] astReuseRejected reason=%s\n", reason.c_str());
    std::fflush(stderr);
}

void renderPlanRejected(const std::string& reason) {
    if (!loggingEnabled()) return;
    std::fprintf(stderr, "[MarklineBuild] render-plan rejected: %s\n", reason.c_str());
}
} // namespace diagnostics
} // namespace md
#endif
