#pragma once

#include "RenderPlan.h"

namespace md {

enum class HarmonyRecordingLayer { Main, Hosted, LineNumbers };

constexpr size_t recordingThreshold(HarmonyRecordingLayer layer) {
    // Short code blocks should not retain multiple native recorders.
    if (layer == HarmonyRecordingLayer::LineNumbers) return RenderPlan::recordingLimit() / 2;
    return RenderPlan::recordingLimit() * (layer == HarmonyRecordingLayer::Main ? 1 : 2);
}

// Line numbers usually grow one command at a time. Keep full pages intact
// and split only the last incomplete page into decreasing powers of two.
// For example, 31 commands use 16 + 8 + 4 + 3. At 32 they become one page.
// Derive boundaries from this publication alone, including after a resize.
constexpr size_t recordingSpan(HarmonyRecordingLayer layer, size_t remaining) {
    size_t span = RenderPlan::recordingLimit();
    if (layer == HarmonyRecordingLayer::LineNumbers) {
        constexpr size_t minimumSpan = 4;
        while (span > minimumSpan && span > remaining) span /= 2;
    }
    return remaining < span ? remaining : span;
}

} // namespace md
