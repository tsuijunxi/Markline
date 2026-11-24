//
//  DiagnosticTrace.h
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "DiagnosticConfig.h"
#include <cstddef>
#include <cstdint>
#include <string>

#if MARKLINE_DIAGNOSTIC_LOGS
#include "DiagnosticTimer.h"
#endif

namespace md {
struct StreamBuildProfile;

namespace diagnostics {
// Disabled builds inline these calls away, including their out-of-line logging code.
#if MARKLINE_DIAGNOSTIC_LOGS
void streamBuild(uint64_t revision, const StreamBuildProfile& profile, bool ready, bool current);
void streamCommit(uint64_t revision, const StreamBuildProfile& profile);
void streamPublication(uint64_t revision, const char* status);
void astReuseRejected(const std::string& reason);
void renderPlanRejected(const std::string& reason);
#else
inline void streamBuild(uint64_t, const StreamBuildProfile&, bool, bool) {}
inline void streamCommit(uint64_t, const StreamBuildProfile&) {}
inline void streamPublication(uint64_t, const char*) {}
inline void astReuseRejected(const std::string&) {}
inline void renderPlanRejected(const std::string&) {}
#endif
// All code-block trace timing and counting lives outside the node builder.
class CodeBlockTrace final {
public:
#if MARKLINE_DIAGNOSTIC_LOGS
    void highlighted();
    void lineCompleted();
    void finish(const std::string& language, size_t bytes, size_t tokens) const;
private:
    DiagnosticTimer buildTimer_;
    DiagnosticTimer highlightTimer_;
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
