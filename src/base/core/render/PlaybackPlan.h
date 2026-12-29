//
//  PlaybackPlan.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderTypes.h"

#include <memory>
#include <string>
#include <limits>
#include <unordered_map>
#include <vector>

namespace md {

class RenderSnapshot;
namespace textgeometry { struct PlaybackBuildScratch; }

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
    // Optional prefix sharing is for the stream builder after source, layout
    // environment and playback geometry inputs have been verified unchanged.
    static PlaybackPlan build(const RenderSnapshot& layout, const PlaybackPlan* previous = nullptr, double reusableBottom = 0.0, int reusableSourceEnd = 0);
    // Geometry-only queries skip the visible-prefix string allocation.
    PlaybackFrame frame(double progress, int resumeSource = -1, bool includeText = true, int visualSourceStart = std::numeric_limits<int>::max()) const;
    // Spends budget only on visible units; hidden ready units advance for free.
    // Overrides reflect user scrolling; absent entries use the layout viewport.
    // Optional unspent budget can continue into the next publication in this tick.
    double advance(double progress, double budget, const std::vector<PlaybackViewport>& overrides = {}, double* remainingBudget = nullptr) const;
private:
    friend class RenderDocument;
    static PlaybackPlan buildWithScratch(const RenderSnapshot& layout, const PlaybackPlan* previous,
                                         double reusableBottom, int reusableSourceEnd, textgeometry::PlaybackBuildScratch& scratch);
    struct Unit {
        FrameRect rect;
        double end = 0.0;
        int sourceEnd = 0;
        size_t textEnd = 0;
        int sourceStart = -1;
        bool rightToLeft = false;
        bool attachment = false;
        bool blankLine = false;
    };
    // Owns one row, never a prior document/plan. Coordinates stay absolute;
    // reuse requires the stable block's position and environment to match.
    struct RowData {
        std::vector<Unit> units;
        std::vector<FrameRect> decorations;
        std::string container;
        std::string text;
        double top = 0.0;
        double bottom = 0.0;
        bool wholeRow = false;
    };
    struct RowEntry {
        std::shared_ptr<const RowData> data;
        double end = 0.0;
        int sourceEnd = 0;
    };
    std::vector<RowEntry> rows_;
    std::unordered_map<std::string, PlaybackViewport> blockViewports_;
    double width_ = 0.0;
    double paintWidth_ = 0.0;
    double height_ = 0.0;
};

} // namespace md
