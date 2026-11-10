//
//  DiagnosticTimer.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <cstdint>

#if (defined(DEBUG) && DEBUG) || defined(_DEBUG)
#define MARKLINE_DEBUG_DIAGNOSTICS 1
#include <chrono>
#define MARKLINE_DIAGNOSTIC(...) do { __VA_ARGS__; } while (false)
#else
#define MARKLINE_DEBUG_DIAGNOSTICS 0
#define MARKLINE_DIAGNOSTIC(...) do {} while (false)
#endif

namespace md {

// Release builds neither read the clock nor retain timestamps for diagnostics.
class DiagnosticTimer final {
public:
    explicit DiagnosticTimer(bool enabled = true)
#if MARKLINE_DEBUG_DIAGNOSTICS
        : enabled_(enabled), start_(enabled ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point())
#endif
    { (void)enabled; }

    uint64_t elapsedNanoseconds() const {
#if MARKLINE_DEBUG_DIAGNOSTICS
        if (!enabled_) return 0;
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start_).count());
#else
        return 0;
#endif
    }

private:
#if MARKLINE_DEBUG_DIAGNOSTICS
    bool enabled_;
    std::chrono::steady_clock::time_point start_;
#endif
};

} // namespace md
