//
//  PlaybackPlan.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderTypes.h"

#include <string>
#include <limits>
#include <unordered_map>
#include <vector>

namespace md {

class RenderSnapshot;

struct PlaybackFrame {
    double progress = 0.0;
    double total = 0.0;
    // Progress of the next visible unit; infinity once complete.
    double nextProgress = std::numeric_limits<double>::infinity();
    double contentHeight = 0.0;
    double rowTop = 0.0;
    int sourceEnd = 0;
    bool complete = true;
    std::vector<FrameRect> clips;
    std::string text;
};

// Immutable geometry index; the host owns the clock and displayed documents.
class PlaybackPlan final {
public:
    static PlaybackPlan build(const RenderSnapshot& layout);
    // Geometry-only queries skip the visible-prefix string allocation.
    PlaybackFrame frame(double progress, int resumeSource = -1, bool includeText = true) const;
private:
    struct Unit {
        FrameRect rect;
        double rowTop = 0.0;
        double rowBottom = 0.0;
        double end = 0.0;
        int sourceEnd = 0;
        size_t textEnd = 0;
        size_t rowStart = 0;
        bool wholeRow = false;
        int sourceStart = -1;
    };
    std::vector<Unit> units_;
    std::unordered_map<size_t, std::vector<FrameRect>> rowDecorations_;
    std::string text_;
    double width_ = 0.0;
    double height_ = 0.0;
};

} // namespace md
