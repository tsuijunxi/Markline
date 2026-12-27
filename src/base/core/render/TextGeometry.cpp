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

namespace md {
namespace textgeometry {

bool contiguousDecodedText(const TextGeometryUnit* previous, const TextGeometryUnit& current) {
    return previous && previous->nodeId >= 0 && previous->nodeId == current.nodeId &&
        previous->decodedTextOffset != std::numeric_limits<size_t>::max() && previous->decodedTextOffset + previous->text.size() == current.decodedTextOffset;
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

bool representedByMoreSpecificItem(const FrameRenderItem& item, const std::vector<const FrameRenderItem*>& candidates) {
    if (item.retainedGlyphRun) return false;
    const double area = rectArea(item.rect);
    for (const FrameRenderItem* candidate : candidates) {
        if (!candidate || candidate == &item || candidate->markdownRegion != item.markdownRegion || candidate->blockContainerId != item.blockContainerId) continue;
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

bool appendRetainedClusterUnits(const FrameRenderItem& item, int structuralBoundaryId, std::vector<TextGeometryUnit>& units) {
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

        TextGeometryUnit unit;
        unit.rect = {left, item.rect.y, right - left, item.rect.height};
        unit.sourceRange = sourceRange;
        unit.text = text;
        unit.blockContainerId = item.blockContainerId;
        unit.baseline = item.baseline;
        unit.lineIndex = item.lineIndex;
        unit.paintOrder = item.paintOrder;
        unit.structuralBoundaryId = structuralBoundaryId;
        unit.nodeId = item.nodeId;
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

void appendFragmentUnits(const FrameRenderItem& item, int structuralBoundaryId, std::vector<TextGeometryUnit>& units) {
    if (appendRetainedClusterUnits(item, structuralBoundaryId, units)) return;

    const int rangeLength = item.sourceRange.end - item.sourceRange.start;
    const std::vector<std::pair<size_t, size_t>> ranges = graphemeRanges(item.textData().text);
    const bool canSplit = ranges.size() > 1 && rangeLength == static_cast<int>(item.textData().text.size());
    if (!canSplit) {
        TextGeometryUnit unit;
        unit.rect = item.rect;
        unit.sourceRange = item.sourceRange;
        unit.text = item.textData().text;
        unit.blockContainerId = item.blockContainerId;
        unit.baseline = item.baseline;
        unit.lineIndex = item.lineIndex;
        unit.paintOrder = item.paintOrder;
        unit.structuralBoundaryId = structuralBoundaryId;
        unit.nodeId = item.nodeId;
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
        TextGeometryUnit unit;
        unit.rect = {unitX, item.rect.y, width, item.rect.height};
        unit.sourceRange = sourceRange;
        unit.text = item.textData().text.substr(range.first, range.second - range.first);
        unit.blockContainerId = item.blockContainerId;
        unit.baseline = item.baseline;
        unit.lineIndex = item.lineIndex;
        unit.paintOrder = item.paintOrder;
        unit.structuralBoundaryId = structuralBoundaryId;
        unit.nodeId = item.nodeId;
        unit.decodedTextOffset = item.decodedTextOffset == std::numeric_limits<size_t>::max() ? item.decodedTextOffset : item.decodedTextOffset + range.first;
        unit.direction = direction;
        units.push_back(std::move(unit));
        if (direction == TextDirection::RightToLeft) right -= width;
        else x += width;
    }
}

std::vector<TextGeometryUnit> collectUnits(const RenderSnapshot& layout, double maximumBottom, bool includeImages, double minimumTop) {
    std::vector<TextGeometryUnit> units;
    std::vector<const FrameRenderItem*> candidates;
    candidates.reserve(layout.fragments().size());
    for (const FrameRenderItem& item : layout.fragments()) {
        if (item.rect.y < minimumTop) continue;
        const bool image = includeImages && item.type == FrameTypeCustomView && !item.imageResourceId.empty() &&
            item.sourceRange.isValid() && item.rect.width > 0 && item.rect.height > 0;
        if ((isSelectable(item) || image) && item.rect.y + item.rect.height <= maximumBottom + 0.01) candidates.push_back(&item);
    }

    size_t unitCapacity = 0;
    for (const auto* item : candidates) {
        const auto& run = item->retainedGlyphRun;
        unitCapacity += run && !run->glyphs.empty() && !run->clusters.empty() ? run->clusters.size() : 1;
    }
    units.reserve(unitCapacity);
    for (const FrameRenderItem* item : candidates) {
        if (item && item->type == FrameTypeCustomView) {
            TextGeometryUnit unit;
            unit.markdownRegion = item->markdownRegion;
            unit.rect = item->rect;
            unit.sourceRange = item->sourceRange;
            unit.text = "[图片]";
            unit.blockContainerId = item->blockContainerId;
            unit.baseline = item->baseline;
            unit.lineIndex = item->lineIndex;
            unit.paintOrder = item->paintOrder;
            unit.structuralBoundaryId = layout.fragmentTextScopes()[static_cast<size_t>(item - layout.fragments().data())].tableCellId;
            unit.nodeId = item->nodeId;
            unit.attachment = true;
            units.push_back(std::move(unit));
            continue;
        }
        if (!item || layout.fragmentTextScopes()[static_cast<size_t>(item - layout.fragments().data())].selectableContainer || representedByMoreSpecificItem(*item, candidates)) continue;
        const size_t firstUnit = units.size();
        appendFragmentUnits(*item, layout.fragmentTextScopes()[static_cast<size_t>(item - layout.fragments().data())].tableCellId, units);
        for (size_t index = firstUnit; index < units.size(); ++index) units[index].markdownRegion = item->markdownRegion;
    }
    // Keep sorting stable and use the exact same comparison, but move compact
    // indices during merge/insertion rather than strings and shared owners.
    std::vector<size_t> order(units.size());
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
        if (left.blockContainerId != right.blockContainerId) return left.blockContainerId < right.blockContainerId;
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
    units.erase(std::unique(units.begin(), units.end(), [](const TextGeometryUnit& left, const TextGeometryUnit& right) {
        return left.markdownRegion == right.markdownRegion && left.sourceRange.start == right.sourceRange.start && left.sourceRange.end == right.sourceRange.end &&
            left.blockContainerId == right.blockContainerId &&
            (!(left.mappedSource || right.mappedSource) ||
                (left.decodedTextOffset != std::numeric_limits<size_t>::max() && left.decodedTextOffset == right.decodedTextOffset));
    }), units.end());
    size_t kept = 0;
    for (size_t index = 0; index < units.size(); ++index) {
        auto& unit = units[index];
        if (unit.zeroAdvanceMark) {
            // A zero-advance mark in a separate font/script run belongs to the
            // same atomic token's preceding visible cluster, without its own hit box.
            if (kept > 0 && units[kept - 1].markdownRegion == unit.markdownRegion && units[kept - 1].blockContainerId == unit.blockContainerId) {
                auto& previous = units[kept - 1];
                const bool sameToken = previous.mappedSource && previous.sourceRange.start == unit.sourceRange.start && previous.sourceRange.end == unit.sourceRange.end;
                const bool adjacent = previous.markdownRegion == unit.markdownRegion && previous.sourceRange.end == unit.sourceRange.start && contiguousDecodedText(&previous, unit);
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
    if (units.capacity() > units.size() + units.size() / 4) units.shrink_to_fit();
    return units;
}

} // namespace textgeometry
} // namespace md
