#pragma once

#include "RenderPlan.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace md {

// Block-local, conservative ink interval. A page owns no viewport state.
// An unknown interval must never suppress playback.
struct RecordingBand {
    double top = std::numeric_limits<double>::infinity();
    double bottom = -std::numeric_limits<double>::infinity();

    void include(const FrameRect& bounds) {
        top = std::min<double>(top, bounds.y);
        bottom = std::max<double>(bottom, bounds.y + bounds.height);
    }
    bool valid() const {
        return bottom > top && std::isfinite(top) && std::isfinite(bottom);
    }
    bool outside(const FrameRect& clip) const {
        // Keep one logical unit at both edges for raster rounding.
        return valid() && clip.height > 0 && std::isfinite(clip.y) && std::isfinite(clip.height) &&
            (bottom + 1 < clip.y || top - 1 > clip.y + clip.height);
    }
};

enum class RecordingLayer { Main, Hosted, LineNumbers };

constexpr size_t recordingThreshold(RecordingLayer layer) {
    // Short code blocks should not retain multiple native recorders.
    if (layer == RecordingLayer::LineNumbers) return RenderPlan::recordingLimit() / 2;
    return RenderPlan::recordingLimit() * (layer == RecordingLayer::Main ? 1 : 2);
}

// Line numbers usually grow one command at a time. Keep full pages intact
// and split only the last incomplete page into decreasing powers of two.
// For example, 31 commands use 16 + 8 + 4 + 3. At 32 they become one page.
// Derive boundaries from this publication alone, including after a resize.
constexpr size_t recordingSpan(RecordingLayer layer, size_t remaining) {
    size_t span = RenderPlan::recordingLimit();
    if (layer == RecordingLayer::LineNumbers) {
        constexpr size_t minimumSpan = 4;
        while (span > minimumSpan && span > remaining) span /= 2;
    }
    return remaining < span ? remaining : span;
}

} // namespace md
