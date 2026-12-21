//
//  PlaybackPlan.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PlaybackPlan.h"

#include "RenderSnapshot.h"
#include "TextGeometry.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace md {

using textgeometry::TextGeometryUnit;
using textgeometry::collectUnits;
using textgeometry::isSelectable;

namespace {

// A fallback font can put an accent in another shaped run, sometimes with a
// nonzero advance. Keep that Unicode grapheme atomic without changing layout
// or splitting a larger shaping cluster. Table cells remain separate scopes.
void joinGraphemes(std::vector<TextGeometryUnit>& units) {
    std::vector<TextGeometryUnit> joined;
    joined.reserve(units.size());
    for (size_t begin = 0; begin < units.size();) {
        size_t end = begin + 1;
        while (end < units.size() && !units[begin].attachment && !units[end].attachment &&
               units[end].structuralBoundaryId == units[begin].structuralBoundaryId &&
               units[end].markdownRegion == units[begin].markdownRegion) ++end;
        std::string text;
        for (size_t i = begin; i < end; ++i) text += units[i].text;
        const auto graphemes = textgeometry::graphemeRanges(text);
        size_t offset = 0, boundary = 0;
        bool separate = true;
        for (size_t i = begin; i < end; ++i) {
            auto& unit = units[i];
            offset += unit.text.size();
            if (separate) joined.push_back(std::move(unit));
            else {
                auto& previous = joined.back();
                const double right = std::max(previous.rect.x + previous.rect.width, unit.rect.x + unit.rect.width);
                const double bottom = std::max(previous.rect.y + previous.rect.height, unit.rect.y + unit.rect.height);
                previous.rect.x = std::min(previous.rect.x, unit.rect.x);
                previous.rect.y = std::min(previous.rect.y, unit.rect.y);
                previous.rect.width = right - previous.rect.x;
                previous.rect.height = bottom - previous.rect.y;
                previous.text += unit.text;
                previous.sourceRange.end = std::max(previous.sourceRange.end, unit.sourceRange.end);
            }
            while (boundary < graphemes.size() && graphemes[boundary].second < offset) ++boundary;
            separate = boundary == graphemes.size() || graphemes[boundary].second == offset;
        }
        begin = end;
    }
    units = std::move(joined);
}

} // namespace

PlaybackPlan PlaybackPlan::build(const RenderSnapshot& layout) {
    PlaybackPlan plan;
    plan.width_ = layout.layoutWidth();
    plan.height_ = layout.layoutHeight();
    plan.paintWidth_ = plan.width_;
    // Completed rows in a local foreground mask must include scrollable text
    // beyond the host viewport, not just the currently visible columns.
    for (const auto& item : layout.fragments())
        plan.paintWidth_ = std::max(plan.paintWidth_, item.rect.x + item.rect.width);
    for (const auto& block : layout.blockContainerPlacements()) {
        if (block.kind != BlockContainerKind::CodeBlock && block.kind != BlockContainerKind::Table) continue;
        const double width = block.viewport.width;
        if (block.identifier.empty() || !std::isfinite(width) || width <= 0) continue;
        const double offset = block.rightToLeft ? std::max(0.0, block.content.width - width) : 0.0;
        plan.blockViewports_[block.identifier] = {block.identifier,
            block.viewport.x + offset + std::max(0.0, std::min(block.pinnedLeadingWidth, width)),
            block.viewport.x + offset + width};
    }
    auto textUnits = collectUnits(layout);
    for (const auto& item : layout.fragments()) if (item.type == FrameTypeCustomView && !item.isContainerChrome) {
        TextGeometryUnit unit;
        unit.rect = item.rect;
        unit.attachment = true;
        unit.sourceRange = item.sourceRange;
        unit.text = item.accessibilityLabel;
        textUnits.push_back(std::move(unit));
    }
    struct Row { FrameRect rect; bool atomic = false; std::vector<TextGeometryUnit> text; int sourceEnd = 0; double cost = 1.0; std::vector<FrameRect> decorations; std::string blockContainerId; };
    std::vector<Row> rows;
    for (const auto& item : layout.fragments()) {
        // Line numbers reveal with their code row but must not anchor progress to the whole block.
        if (item.semantic == RenderSemantic::CodeLineNumber || item.isContainerChrome) continue;
        const bool tableCell = item.type == FrameTypeTableCell;
        const bool attachment = item.type == FrameTypeCustomView;
        const bool code = (item.type == FrameTypeText || item.type == FrameTypeInline || item.type == FrameTypeLine) && item.semantic == RenderSemantic::CodeBlock;
        const bool rule = item.type == FrameTypeRule && item.semantic == RenderSemantic::HorizontalRule;
        if ((!isSelectable(item) && !tableCell && !attachment && !code && !rule) || item.rect.height <= 0.0) continue;
        // Glyph-bearing code and cells use the same cluster pacing as prose.
        // Empty code rows take one step; attachments/rules remain atomic.
        rows.push_back({item.rect, (attachment && item.blockContainerId.empty()) || rule, {}, std::max(0, item.markdownRegion ? item.markdownRegion->ownerRange.end : item.sourceRange.end), attachment || rule ? 4.0 : 1.0, {}, item.blockContainerId});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.rect.y < b.rect.y; });
    std::vector<Row> bands;
    for (auto& row : rows) {
        if (!bands.empty() && row.rect.y < bands.back().rect.y + bands.back().rect.height - 0.01) {
            auto& band = bands.back();
            const double bottom = std::max(band.rect.y + band.rect.height, row.rect.y + row.rect.height);
            band.rect.height = bottom - band.rect.y;
            band.atomic = band.atomic || row.atomic;
            band.cost = std::max(band.cost, row.cost);
            band.sourceEnd = std::max(band.sourceEnd, row.sourceEnd);
        } else bands.push_back(std::move(row));
    }
    for (auto& unit : textUnits) {
        auto next = std::upper_bound(bands.begin(), bands.end(), unit.rect.y + 0.01, [](double y, const Row& row) { return y < row.rect.y; });
        if (next != bands.begin()) (--next)->text.push_back(std::move(unit));
    }
    for (const auto& item : layout.fragments()) {
        if (item.semantic != RenderSemantic::ListMarker && item.semantic != RenderSemantic::QuoteRule && item.semantic != RenderSemantic::CodeLineNumber) continue;
        auto band = std::upper_bound(bands.begin(), bands.end(), item.rect.y + 0.01, [](double y, const Row& row) { return y < row.rect.y; });
        if (band != bands.begin()) --band;
        for (; band != bands.end() && band->rect.y < item.rect.y + item.rect.height; ++band) {
            const double top = std::max(item.rect.y, band->rect.y);
            const double bottom = std::min(item.rect.y + item.rect.height, band->rect.y + band->rect.height);
            if (bottom > top) band->decorations.push_back({item.rect.x, top, item.rect.width, bottom - top});
        }
    }
    double cost = 0.0;
    int sourceEnd = 0;
    for (auto& band : bands) {
        std::stable_sort(band.text.begin(), band.text.end(), [](const TextGeometryUnit& a, const TextGeometryUnit& b) {
            if (a.sourceRange.start != b.sourceRange.start) return a.sourceRange.start < b.sourceRange.start;
            return a.decodedTextOffset < b.decodedTextOffset;
        });
        if (!band.blockContainerId.empty()) joinGraphemes(band.text);
        if (!plan.text_.empty()) plan.text_ += '\n';
        const size_t rowStart = plan.units_.size();
        if (!band.blockContainerId.empty()) plan.rowContainers_[rowStart] = std::move(band.blockContainerId);
        if (!band.decorations.empty()) plan.rowDecorations_[rowStart] = std::move(band.decorations);
        if (band.atomic || band.text.empty()) {
            int sourceStart = std::max(0, band.sourceEnd);
            for (const auto& unit : band.text) {
                plan.text_ += unit.text;
                if (unit.sourceRange.isValid()) sourceStart = std::min(sourceStart, unit.sourceRange.start);
            }
            sourceEnd = std::max(sourceEnd, band.sourceEnd);
            cost += band.cost;
            plan.units_.push_back({{0, band.rect.y, plan.paintWidth_, band.rect.height}, band.rect.y, band.rect.y + band.rect.height, cost, sourceEnd, plan.text_.size(), rowStart, true, sourceStart, false, false, !band.atomic && band.text.empty()});
        } else {
            for (const auto& unit : band.text) {
                plan.text_ += unit.text;
                sourceEnd = std::max(sourceEnd, unit.sourceRange.end);
                cost += unit.attachment ? 4.0 : 1.0;
                plan.units_.push_back({unit.rect, band.rect.y, band.rect.y + band.rect.height, cost, sourceEnd, plan.text_.size(), rowStart, false, unit.sourceRange.start, unit.direction == TextDirection::RightToLeft, unit.attachment || bool(unit.markdownRegion)});
            }
        }
    }
    return plan;
}

double PlaybackPlan::advance(double progress, double budget, const std::vector<PlaybackViewport>& overrides) const {
    const double total = units_.empty() ? 0.0 : units_.back().end;
    if (!std::isfinite(progress)) progress = progress > 0 ? total : 0.0;
    double cursor = std::max(0.0, std::min(progress, total));
    if (!std::isfinite(budget) || budget < 0) return cursor;
    auto next = std::upper_bound(units_.begin(), units_.end(), cursor,
        [](double value, const Unit& unit) { return value < unit.end; });
    size_t row = std::numeric_limits<size_t>::max();
    const PlaybackViewport* viewport = nullptr;
    for (; next != units_.end(); ++next) {
        if (row != next->rowStart) {
            row = next->rowStart;
            viewport = nullptr;
            const auto container = rowContainers_.find(row);
            if (container != rowContainers_.end()) {
                const auto fallback = blockViewports_.find(container->second);
                if (fallback != blockViewports_.end()) {
                    viewport = &fallback->second;
                    for (const auto& override : overrides) {
                        if (override.blockContainerId == container->second && std::isfinite(override.left) &&
                            std::isfinite(override.right) && override.right >= override.left) {
                            viewport = &override;
                            break;
                        }
                    }
                }
            }
        }
        const bool hidden = viewport && !next->wholeRow &&
            (next->rect.x + next->rect.width <= viewport->left || next->rect.x >= viewport->right);
        if (!hidden) {
            const double cost = next->end - cursor;
            if (budget < cost) return cursor + budget;
            budget -= cost;
        }
        cursor = next->end;
        // Continue through hidden units even after spending the last visible
        // unit's budget. No extra tick is required to cross an invisible tail.
    }
    return cursor;
}

PlaybackFrame PlaybackPlan::frame(double progress, int resumeSource, bool includeText, int visualSourceStart) const {
    PlaybackFrame result;
    result.total = units_.empty() ? 0.0 : units_.back().end;
    if (!std::isfinite(progress)) progress = progress > 0 ? result.total : 0.0;
    result.progress = std::max(0.0, std::min(progress, result.total));
    if (resumeSource >= 0) {
        auto next = std::upper_bound(units_.begin(), units_.end(), resumeSource, [](int offset, const Unit& unit) { return offset < unit.sourceEnd; });
        // A visible cluster may acquire a combining mark/ligature on append.
        // Keep that intersecting cluster visible, without exposing the rest of its row.
        if (next != units_.end() && next->sourceStart >= 0 && next->sourceStart < resumeSource) ++next;
        if (next != units_.begin()) result.progress = std::max(result.progress, (next - 1)->end);
    }
    // The source suffix is monotonic in playback order; binary search avoids
    // scanning stable paragraphs on each animation frame.
    const auto revealedEnd = std::upper_bound(units_.begin(), units_.end(), result.progress,
        [](double value, const Unit& unit) { return value < unit.end; });
    if (revealedEnd != units_.begin()) {
        const auto& last = *(revealedEnd - 1);
        result.hasTrailingCaret = true;
        result.trailingRightToLeft = last.rightToLeft;
        result.trailingCaret = {last.blankLine ? 0.0 : (last.rightToLeft ? last.rect.x : last.rect.x + last.rect.width),
            last.rowTop, 0.0, last.rowBottom - last.rowTop};
        const auto container = rowContainers_.find(last.rowStart);
        if (container != rowContainers_.end()) result.trailingBlockContainerId = container->second;
    }
    if (visualSourceStart != std::numeric_limits<int>::max()) {
        const auto begin = std::upper_bound(units_.begin(), revealedEnd, visualSourceStart,
            [](int source, const Unit& unit) { return source < unit.sourceEnd; });
        for (auto unit = begin; unit != revealedEnd; ++unit) {
            if (unit->wholeRow || unit->attachment) continue;
            const auto container = rowContainers_.find(unit->rowStart);
            result.visualUnits.push_back({unit->rect, unit->sourceStart, unit->sourceEnd, unit->end,
                unit->rightToLeft, unit->attachment, container == rowContainers_.end() ? std::string() : container->second});
        }
    }
    result.complete = result.progress >= result.total;
    if (result.complete) {
        result.contentHeight = height_;
        if (includeText) result.text = text_;
        result.sourceEnd = units_.empty() ? 0 : units_.back().sourceEnd;
        result.clips.push_back({0, 0, width_, height_});
        return result;
    }
    const auto next = std::upper_bound(units_.begin(), units_.end(), result.progress, [](double value, const Unit& unit) { return value < unit.end; });
    result.nextProgress = next == units_.end() ? result.total : next->end;
    if (next == units_.begin()) return result;
    const auto& last = *(next - 1);
    result.sourceEnd = last.sourceEnd;
    result.rowTop = last.rowTop;
    if (includeText) result.text = text_.substr(0, last.textEnd);
    result.contentHeight = last.rowBottom;
    const auto container = rowContainers_.find(last.rowStart);
    if (container != rowContainers_.end()) {
        result.activeBlockContainerId = container->second;
        result.chromeClips.push_back({0, 0, width_, result.contentHeight});
    }
    if (next == units_.end() || next->rowStart != last.rowStart || last.wholeRow) {
        result.clips.push_back({0, 0, paintWidth_, result.contentHeight});
    } else {
        if (last.rowTop > 0) result.clips.push_back({0, 0, paintWidth_, last.rowTop});
        const auto decorations = rowDecorations_.find(last.rowStart);
        if (decorations != rowDecorations_.end()) result.clips.insert(result.clips.end(), decorations->second.begin(), decorations->second.end());
        for (size_t i = last.rowStart; i < static_cast<size_t>(next - units_.begin()); ++i) result.clips.push_back(units_[i].rect);
    }
    return result;
}

} // namespace md
