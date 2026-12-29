//
//  TextGeometry.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TextGeometry.h"

#include "GlyphRunPaint.h"
#include "RenderSnapshot.h"
#include "TextBoundary.h"
#include "UnicodeUtil.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <type_traits>

namespace md {
namespace textgeometry {

template<class Unit>
static bool contiguousOffsets(const Unit* previous, const Unit& current) {
    return previous && previous->nodeId >= 0 && previous->nodeId == current.nodeId &&
        previous->decodedTextOffset != std::numeric_limits<size_t>::max() && previous->decodedTextOffset + previous->text.size() == current.decodedTextOffset;
}

bool contiguousDecodedText(const TextGeometryUnit* previous, const TextGeometryUnit& current) {
    return contiguousOffsets(previous, current);
}

bool hasCombiningMark(const std::string& text) {
    for (const auto& codePoint : decodeUtf8(text)) {
        const std::string category = unicodeCategory(codePoint.value);
        if (!category.empty() && category.front() == 'M') return true;
    }
    return false;
}

bool isSelectable(const FrameRenderItem& item) {
    return (item.type == FrameTypeText || item.type == FrameTypeInline) && item.semantic != RenderSemantic::CodeLineNumber && item.semantic != RenderSemantic::ListMarker &&
           !item.textData().text.empty() && item.sourceRange.isValid() && item.rect.height > 0.0 &&
           (item.rect.width > 0.0 || (item.retainedGlyphRun && hasCombiningMark(item.textData().text)));
}

double displayWeight(const std::string& text) {
    double weight = 0.0;
    for (const UnicodeCodePoint& codePoint : decodeUtf8(text)) {
        if (codePoint.value == '\t') weight += 4.0;
        else weight += std::max(1, charWidth(codePoint.value));
    }
    return std::max(1.0, weight);
}

double rectArea(const FrameRect& rect) {
    return std::max(0.0, rect.width) * std::max(0.0, rect.height);
}

bool rangesContain(SourceRange outer, SourceRange inner) {
    return outer.isValid() && inner.isValid() && outer.start <= inner.start && outer.end >= inner.end;
}

bool rectsOverlap(const FrameRect& left, const FrameRect& right) {
    return left.x < right.x + right.width && right.x < left.x + left.width && left.y < right.y + right.height && right.y < left.y + left.height;
}

bool representedByMoreSpecificItem(const FrameRenderItem& item, const std::vector<size_t>& candidates, const RenderSnapshot& layout) {
    if (item.retainedGlyphRun) return false;
    const double area = rectArea(item.rect);
    for (const auto index : candidates) {
        const auto* candidate = &layout.fragments()[index];
        if (!candidate || candidate == &item || candidate->markdownRegion != item.markdownRegion || candidate->blockContainerId() != item.blockContainerId()) continue;
        if (!rangesContain(item.sourceRange, candidate->sourceRange) || !rectsOverlap(item.rect, candidate->rect)) continue;
        const bool narrowerRange = item.sourceRange.start < candidate->sourceRange.start || item.sourceRange.end > candidate->sourceRange.end;
        const bool smallerGeometry = rectArea(candidate->rect) + 0.5 < area;
        if ((candidate->retainedGlyphRun || narrowerRange) && smallerGeometry) return true;
    }
    return false;
}

std::vector<std::pair<size_t, size_t>> graphemeRanges(const std::string& text) {
    std::vector<std::pair<size_t, size_t>> result;
    size_t start = 0;
    for (const TextBoundary& boundary : collectGraphemeBreaksUtf8(text)) {
        if (boundary.strength != TextBoundaryStrength::Allow || boundary.offset <= start) continue;
        result.push_back({start, boundary.offset});
        start = boundary.offset;
    }
    if (start < text.size()) result.push_back({start, text.size()});
    return result;
}

static void setFragment(TextGeometryUnit& unit, const FrameRenderItem& item) {
    unit.markdownRegion = item.markdownRegion;
    unit.blockContainerId = item.blockContainerId();
    unit.baseline = item.baseline;
    unit.lineIndex = item.lineIndex;
    unit.paintOrder = item.paintOrder;
    unit.nodeId = item.nodeId;
}

static const std::string& containerId(const TextGeometryUnit& unit) {
    return unit.blockContainerId;
}

static void setFragment(PlaybackGeometryUnit& unit, const FrameRenderItem& item) {
    unit.markdownRegion = item.markdownRegion.get();
    unit.container = &item.blockContainerId();
    unit.paintOrder = item.paintOrder;
    unit.nodeId = item.nodeId;
}

static const std::string& containerId(const PlaybackGeometryUnit& unit) {
    return *unit.container;
}

template<class Unit>
static bool appendRetainedClusterUnits(const FrameRenderItem& item, int structuralBoundaryId, std::vector<Unit>& units) {
    const std::shared_ptr<const GlyphRunPaintContract>& run = item.retainedGlyphRun;
    if (!run || run->clusters.empty() || run->glyphs.empty()) return false;

    for (const GlyphPaintCluster& cluster : run->clusters) {
        if (cluster.utf8Start >= run->textPaint.text.size() || cluster.utf8End <= cluster.utf8Start) continue;
        const size_t textEnd = std::min<size_t>(cluster.utf8End, run->textPaint.text.size());
        const size_t glyphEnd = std::min<size_t>(cluster.glyphEnd, run->glyphs.size());
        const size_t glyphStart = std::min<size_t>(cluster.glyphStart, glyphEnd);
        if (glyphStart >= glyphEnd) continue;

        double left = std::numeric_limits<double>::max();
        double right = std::numeric_limits<double>::lowest();
        for (size_t glyphIndex = glyphStart; glyphIndex < glyphEnd; ++glyphIndex) {
            const GlyphPaintSpan& glyph = run->glyphs[glyphIndex];
            left = std::min(left, std::min(glyph.x, glyph.x + glyph.xAdvance));
            right = std::max(right, std::max(glyph.x, glyph.x + glyph.xAdvance));
        }
        if (!std::isfinite(left) || !std::isfinite(right)) continue;

        SourceRange sourceRange = cluster.sourceRange;
        if (!sourceRange.isValid() && item.sourceRange.isValid()) {
            sourceRange = {item.sourceRange.start + static_cast<int>(cluster.utf8Start), item.sourceRange.start + static_cast<int>(textEnd)};
        }
        if (!sourceRange.isValid()) continue;

        const std::string text = run->textPaint.text.substr(cluster.utf8Start, textEnd - cluster.utf8Start);
        const bool mappedSource = sourceRange.end - sourceRange.start != static_cast<int>(text.size());
        const bool zeroAdvanceMark = right - left <= 0.01 && hasCombiningMark(text);
        if (right - left <= 0.01 && !zeroAdvanceMark) continue;

        Unit unit;
        unit.rect = {left, item.rect.y, right - left, item.rect.height};
        unit.sourceRange = sourceRange;
        unit.text = text;
        setFragment(unit, item);
        unit.structuralBoundaryId = structuralBoundaryId;
        unit.direction = run->direction;
        unit.mappedSource = mappedSource;
        unit.zeroAdvanceMark = zeroAdvanceMark;
        unit.decodedTextOffset = item.decodedTextOffset == std::numeric_limits<size_t>::max()
            ? item.decodedTextOffset : item.decodedTextOffset + cluster.utf8Start;
        units.push_back(std::move(unit));
    }
    // A retained run is authoritative even when it contains only zero-advance
    // format controls. Falling back to the item's box would select empty space.
    return true;
}

template<class Unit>
static void appendFragmentUnits(const FrameRenderItem& item, int structuralBoundaryId, std::vector<Unit>& units) {
    if (appendRetainedClusterUnits(item, structuralBoundaryId, units)) return;

    const int rangeLength = item.sourceRange.end - item.sourceRange.start;
    const std::vector<std::pair<size_t, size_t>> ranges = graphemeRanges(item.textData().text);
    const bool canSplit = ranges.size() > 1 && rangeLength == static_cast<int>(item.textData().text.size());
    if (!canSplit) {
        Unit unit;
        unit.rect = item.rect;
        unit.sourceRange = item.sourceRange;
        unit.text = item.textData().text;
        setFragment(unit, item);
        unit.structuralBoundaryId = structuralBoundaryId;
        unit.decodedTextOffset = item.decodedTextOffset;
        unit.direction = item.retainedGlyphRun ? item.retainedGlyphRun->direction : TextDirection::LeftToRight;
        units.push_back(std::move(unit));
        return;
    }

    double totalWeight = 0.0;
    std::vector<double> weights;
    weights.reserve(ranges.size());
    for (const auto& range : ranges) {
        const double weight = displayWeight(item.textData().text.substr(range.first, range.second - range.first));
        weights.push_back(weight);
        totalWeight += weight;
    }
    const TextDirection direction = item.retainedGlyphRun ? item.retainedGlyphRun->direction : TextDirection::LeftToRight;
    double x = item.rect.x;
    double right = item.rect.x + item.rect.width;
    for (size_t index = 0; index < ranges.size(); ++index) {
        const auto& range = ranges[index];
        double width = item.rect.width * weights[index] / totalWeight;
        if (index + 1 == ranges.size()) width = direction == TextDirection::RightToLeft ? right - item.rect.x : item.rect.x + item.rect.width - x;
        const double unitX = direction == TextDirection::RightToLeft ? right - width : x;
        const SourceRange sourceRange = {item.sourceRange.start + static_cast<int>(range.first), item.sourceRange.start + static_cast<int>(range.second)};
        Unit unit;
        unit.rect = {unitX, item.rect.y, width, item.rect.height};
        unit.sourceRange = sourceRange;
        unit.text = item.textData().text.substr(range.first, range.second - range.first);
        setFragment(unit, item);
        unit.structuralBoundaryId = structuralBoundaryId;
        unit.decodedTextOffset = item.decodedTextOffset == std::numeric_limits<size_t>::max() ? item.decodedTextOffset : item.decodedTextOffset + range.first;
        unit.direction = direction;
        units.push_back(std::move(unit));
        if (direction == TextDirection::RightToLeft) right -= width;
        else x += width;
    }
}

template<class Unit>
static void collectGeometry(const RenderSnapshot& layout, double maximumBottom, bool includeImages, double minimumTop,
                            size_t appendCapacity, std::vector<Unit>& units, std::vector<size_t>& candidates, std::vector<size_t>& order) {
    units.clear();
    candidates.clear();
    if (minimumTop <= 0) candidates.reserve(layout.fragments().size());
    layout.fragments().visitRuns([&](const auto& metrics, size_t first, size_t end) {
        if (metrics.lastTop < minimumTop) return;
        for (size_t index = first; index < end; ++index) {
            const auto& item = layout.fragments()[index];
            if (item.rect.y < minimumTop) continue;
            const bool image = includeImages && item.type == FrameTypeCustomView && !item.interactionData().imageResourceId.empty() &&
                item.sourceRange.isValid() && item.rect.width > 0 && item.rect.height > 0;
            if ((isSelectable(item) || image) && item.rect.y + item.rect.height <= maximumBottom + 0.01) candidates.push_back(index);
        }
    });

    size_t unitCapacity = 0;
    for (const auto index : candidates) {
        const auto& run = layout.fragments()[index].retainedGlyphRun;
        unitCapacity += run && !run->glyphs.empty() && !run->clusters.empty() ? run->clusters.size() : 1;
    }
    units.reserve(unitCapacity + appendCapacity);
    for (const auto index : candidates) {
        const auto* item = &layout.fragments()[index];
        if (item && item->type == FrameTypeCustomView) {
            Unit unit;
            setFragment(unit, *item);
            unit.rect = item->rect;
            unit.sourceRange = item->sourceRange;
            unit.text = "[图片]";
            unit.structuralBoundaryId = layout.fragmentTextScopes()[index].tableCellId;
            unit.attachment = true;
            units.push_back(std::move(unit));
            continue;
        }
        if (!item || layout.fragmentTextScopes()[index].selectableContainer || representedByMoreSpecificItem(*item, candidates, layout)) continue;
        appendFragmentUnits(*item, layout.fragmentTextScopes()[index].tableCellId, units);
    }
    // Keep sorting stable and use the exact same comparison, but move compact
    // indices during merge/insertion rather than strings and shared owners.
    order.resize(units.size());
    std::iota(order.begin(), order.end(), size_t{0});
    std::stable_sort(order.begin(), order.end(), [&units](size_t a, size_t b) {
        const auto& left = units[a];
        const auto& right = units[b];
        const auto leftOwner = left.markdownRegion ? left.markdownRegion->ownerRange.start : left.sourceRange.start;
        const auto rightOwner = right.markdownRegion ? right.markdownRegion->ownerRange.start : right.sourceRange.start;
        if (leftOwner != rightOwner) return leftOwner < rightOwner;
        if (left.markdownRegion != right.markdownRegion) return left.paintOrder < right.paintOrder;
        if (left.sourceRange.start != right.sourceRange.start) return left.sourceRange.start < right.sourceRange.start;
        if (left.sourceRange.end != right.sourceRange.end) return left.sourceRange.end < right.sourceRange.end;
        if (containerId(left) != containerId(right)) return containerId(left) < containerId(right);
        if (left.mappedSource || right.mappedSource) return left.decodedTextOffset < right.decodedTextOffset;
        const double leftArea = rectArea(left.rect);
        const double rightArea = rectArea(right.rect);
        if (std::abs(leftArea - rightArea) > 0.5) return leftArea < rightArea;
        return left.paintOrder > right.paintOrder;
    });
    // Apply each permutation cycle once. This needs one temporary unit instead
    // of a second full geometry vector, and leaves already ordered units alone.
    for (size_t first = 0; first < order.size(); ++first) {
        if (order[first] == first) continue;
        auto value = std::move(units[first]);
        size_t current = first;
        while (order[current] != first) {
            const size_t next = order[current];
            units[current] = std::move(units[next]);
            order[current] = current;
            current = next;
        }
        units[current] = std::move(value);
        order[current] = current;
    }
    units.erase(std::unique(units.begin(), units.end(), [](const Unit& left, const Unit& right) {
        return left.markdownRegion == right.markdownRegion && left.sourceRange.start == right.sourceRange.start && left.sourceRange.end == right.sourceRange.end &&
            containerId(left) == containerId(right) &&
            (!(left.mappedSource || right.mappedSource) ||
                (left.decodedTextOffset != std::numeric_limits<size_t>::max() && left.decodedTextOffset == right.decodedTextOffset));
    }), units.end());
    size_t kept = 0;
    for (size_t index = 0; index < units.size(); ++index) {
        auto& unit = units[index];
        if (unit.zeroAdvanceMark) {
            // A zero-advance mark in a separate font/script run belongs to the
            // same atomic token's preceding visible cluster, without its own hit box.
            if (kept > 0 && units[kept - 1].markdownRegion == unit.markdownRegion && containerId(units[kept - 1]) == containerId(unit)) {
                auto& previous = units[kept - 1];
                const bool sameToken = previous.mappedSource && previous.sourceRange.start == unit.sourceRange.start && previous.sourceRange.end == unit.sourceRange.end;
                const bool adjacent = previous.markdownRegion == unit.markdownRegion && previous.sourceRange.end == unit.sourceRange.start && contiguousOffsets(&previous, unit);
                if (sameToken || adjacent) {
                    previous.text += unit.text;
                    previous.sourceRange.end = std::max(previous.sourceRange.end, unit.sourceRange.end);
                    previous.mappedSource = previous.mappedSource || unit.mappedSource;
                }
            }
        } else {
            if (kept != index) units[kept] = std::move(unit);
            ++kept;
        }
    }
    units.resize(kept);
}

std::vector<TextGeometryUnit> collectUnits(const RenderSnapshot& layout, double maximumBottom, bool includeImages, double minimumTop, size_t appendCapacity) {
    std::vector<TextGeometryUnit> units;
    std::vector<size_t> candidates, order;
    collectGeometry(layout, maximumBottom, includeImages, minimumTop, appendCapacity, units, candidates, order);
    if (!appendCapacity && units.capacity() > units.size() + units.size() / 4) units.shrink_to_fit();
    return units;
}

void collectPlaybackUnits(const RenderSnapshot& layout, double minimumTop, size_t attachments, PlaybackBuildScratch& scratch) {
    collectGeometry(layout, std::numeric_limits<double>::infinity(), false, minimumTop, attachments,
                    scratch.units, scratch.candidates, scratch.order);
}

void PlaybackBuildScratch::reset() {
    // Destroy borrowed references and owned strings before the snapshot goes
    // away. Keep at most 256 KiB across builds, even after a very large input.
    const auto release = [](auto& values, size_t budget) {
        using Buffer = typename std::decay<decltype(values)>::type;
        if (values.capacity() > budget / sizeof(typename Buffer::value_type)) Buffer().swap(values);
        else values.clear();
    };
    release(units, 224 * 1024);
    release(candidates, 16 * 1024);
    release(order, 16 * 1024);
}

} // namespace textgeometry
} // namespace md
