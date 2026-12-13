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
