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

// Horizontal body interval in unscrolled document-content coordinates.
// The pinned gutter is excluded; vertical clipping does not affect pacing.
struct PlaybackViewport {
    std::string blockContainerId;
    double left = 0.0;
    double right = 0.0;
};

// A shaped/grapheme unit in logical document coordinates. Attachments never fade.
struct PlaybackVisualUnit {
    FrameRect rect;
    int sourceStart = -1;
    int sourceEnd = -1;
    double progress = 0.0;
    bool rightToLeft = false;
    bool attachment = false;
    std::string blockContainerId;
};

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
    // The active native block shows its row chrome independently of glyphs.
    // Empty outside a partially revealed code/table row. Coordinates stay in
    // document content space, including horizontally overflowing glyphs.
    std::string activeBlockContainerId;
    std::vector<FrameRect> chromeClips;
    std::string text;
    // Insertion edge of the last revealed unit; width is zero. Hosts place the
    // indicator without adding a character to Markdown or changing layout.
    FrameRect trailingCaret;
    bool hasTrailingCaret = false;
    bool trailingRightToLeft = false;
    std::string trailingBlockContainerId;
    // Opt-in geometry for revealed units intersecting a source suffix. The host
    // retains timestamps; a new publication can reproject the same active suffix.
    std::vector<PlaybackVisualUnit> visualUnits;
};

// Immutable geometry index; the host owns the clock and displayed documents.
class PlaybackPlan final {
public:
    static PlaybackPlan build(const RenderSnapshot& layout);
    // Geometry-only queries skip the visible-prefix string allocation.
    PlaybackFrame frame(double progress, int resumeSource = -1, bool includeText = true, int visualSourceStart = std::numeric_limits<int>::max()) const;
    // Spends budget only on visible units; hidden ready units advance for free.
    // Overrides reflect user scrolling; absent entries use the layout viewport.
    double advance(double progress, double budget, const std::vector<PlaybackViewport>& overrides = {}) const;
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
        bool rightToLeft = false;
        bool attachment = false;
        bool blankLine = false;
    };
    std::vector<Unit> units_;
    std::unordered_map<size_t, std::vector<FrameRect>> rowDecorations_;
    std::unordered_map<size_t, std::string> rowContainers_;
    std::unordered_map<std::string, PlaybackViewport> blockViewports_;
    std::string text_;
    double width_ = 0.0;
    double paintWidth_ = 0.0;
    double height_ = 0.0;
};

} // namespace md
