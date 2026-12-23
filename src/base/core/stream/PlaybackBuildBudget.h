//
//  PlaybackBuildBudget.h
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <algorithm>
#include <cmath>

namespace md {

// Online safety estimate, not a proof of future latency. Wait until the current
// playback has this much time left, then build the newest accumulated revision.
// A slow sample takes effect immediately; recent peaks decay gradually.
class PlaybackBuildBudget final {
public:
    void observePreparation(double seconds) { observe(preparation_, seconds); }
    void observeMount(double seconds) { observe(mount_, seconds); }
    double leadSeconds() const {
        if (preparation_ < 0) return 0.5; // No latency evidence yet.
        return 0.05 + 1.5 * (preparation_ + std::max(0.0, mount_));
    }
private:
    static void observe(double& peak, double sample) {
        if (!std::isfinite(sample) || sample < 0) return;
        peak = std::max(sample, std::max(0.0, peak) * 0.9);
    }
    double preparation_ = -1;
    double mount_ = -1;
};

} // namespace md
