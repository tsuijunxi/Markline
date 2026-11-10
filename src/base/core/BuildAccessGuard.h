//
//  BuildAccessGuard.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "DiagnosticTimer.h"

#include <atomic>
#include <stdexcept>
#include <string>

namespace md {

// Debug-only misuse detection, not a lock or a replacement for caller serialization.
class BuildAccessGuard final {
public:
    BuildAccessGuard(std::atomic_flag& active, const char* owner) : active_(active) {
#if MARKLINE_DEBUG_DIAGNOSTICS
        if (active_.test_and_set(std::memory_order_acquire)) throw std::logic_error(std::string(owner) + ": concurrent or reentrant build access");
#else
        (void)active_;
        (void)owner;
#endif
    }

    ~BuildAccessGuard() {
#if MARKLINE_DEBUG_DIAGNOSTICS
        active_.clear(std::memory_order_release);
#endif
    }

    BuildAccessGuard(const BuildAccessGuard&) = delete;
    BuildAccessGuard& operator=(const BuildAccessGuard&) = delete;

private:
    std::atomic_flag& active_;
};

} // namespace md
