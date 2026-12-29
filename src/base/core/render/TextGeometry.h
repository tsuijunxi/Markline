//
//  TextGeometry.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderTypes.h"
#include "TextShaper.h"

#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace md {

class RenderSnapshot;

namespace textgeometry {

struct TextGeometryUnit {
    std::shared_ptr<const MarkdownRegionSource> markdownRegion;
    FrameRect rect;
    SourceRange sourceRange;
    std::string text;
    std::string blockContainerId;
    double baseline = 0.0;
    int lineIndex = -1;
    int paintOrder = 0;
    int structuralBoundaryId = -1;
    int nodeId = -1;
    TextDirection direction = TextDirection::LeftToRight;
    bool mappedSource = false;
    bool zeroAdvanceMark = false;
    bool attachment = false;
    size_t decodedTextOffset = std::numeric_limits<size_t>::max();
    size_t logicalStart = 0;
    size_t logicalEnd = 0;
};

// Scratch storage for PlaybackPlan::build only. The snapshot owns the region
// and container until build returns. Selection keeps its owning geometry.
struct PlaybackGeometryUnit {
    FrameRect rect;
    SourceRange sourceRange;
    std::string text;
    const MarkdownRegionSource* markdownRegion = nullptr;
    const std::string* container = nullptr;
    size_t decodedTextOffset = std::numeric_limits<size_t>::max();
    int paintOrder = 0;
    int structuralBoundaryId = -1;
    int nodeId = -1;
    TextDirection direction = TextDirection::LeftToRight;
    bool mappedSource = false;
    bool zeroAdvanceMark = false;
    bool attachment = false;
};

// Owned by one serialized stream builder, never by the published snapshot.
// The two index buffers are reused for row assignment after geometry sorting.
struct PlaybackBuildScratch {
    std::vector<PlaybackGeometryUnit> units;
    std::vector<size_t> candidates;
    std::vector<size_t> order;
    void reset();
};

void collectPlaybackUnits(const RenderSnapshot& layout, double minimumTop, size_t attachments, PlaybackBuildScratch& scratch);

bool contiguousDecodedText(const TextGeometryUnit* previous, const TextGeometryUnit& current);
bool isSelectable(const FrameRenderItem& item);
double rectArea(const FrameRect& rect);
std::vector<std::pair<size_t, size_t>> graphemeRanges(const std::string& text);
std::vector<TextGeometryUnit> collectUnits(const RenderSnapshot& layout, double maximumBottom = std::numeric_limits<double>::infinity(), bool includeImages = false, double minimumTop = -std::numeric_limits<double>::infinity(), size_t appendCapacity = 0);

} // namespace textgeometry
} // namespace md
