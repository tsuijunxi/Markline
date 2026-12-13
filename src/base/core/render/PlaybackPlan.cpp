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

PlaybackPlan PlaybackPlan::build(const RenderSnapshot& layout) {
    PlaybackPlan plan;
    plan.width_ = layout.layoutWidth();
    plan.height_ = layout.layoutHeight();
    auto textUnits = collectUnits(layout);
    for (const auto& item : layout.fragments()) if (item.type == FrameTypeCustomView && !item.isContainerChrome) {
        TextGeometryUnit unit;
        unit.rect = item.rect;
        unit.sourceRange = item.sourceRange;
        unit.text = item.accessibilityLabel;
        textUnits.push_back(std::move(unit));
    }
    struct Row { FrameRect rect; bool atomic = false; std::vector<TextGeometryUnit> text; int sourceEnd = 0; double cost = 4.0; std::vector<FrameRect> decorations; };
    std::vector<Row> rows;
    for (const auto& item : layout.fragments()) {
        // Line numbers reveal with their code row but must not anchor progress to the whole block.
        if (item.semantic == RenderSemantic::CodeLineNumber || item.isContainerChrome) continue;
        const bool tableCell = item.type == FrameTypeTableCell;
        const bool attachment = item.type == FrameTypeCustomView;
        const bool code = (item.type == FrameTypeText || item.type == FrameTypeInline || item.type == FrameTypeLine) && item.semantic == RenderSemantic::CodeBlock;
        const bool rule = item.type == FrameTypeRule && item.semantic == RenderSemantic::HorizontalRule;
        if ((!isSelectable(item) && !tableCell && !attachment && !code && !rule) || item.rect.height <= 0.0) continue;
        // At the default 60 units/second, code/table rows pause for 250 ms.
        rows.push_back({item.rect, tableCell || attachment || code || rule, {}, std::max(0, item.markdownRegion ? item.markdownRegion->ownerRange.end : item.sourceRange.end), code || tableCell ? 15.0 : 4.0});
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
        if (item.semantic != RenderSemantic::ListMarker && item.semantic != RenderSemantic::QuoteRule) continue;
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
        if (!plan.text_.empty()) plan.text_ += '\n';
        const size_t rowStart = plan.units_.size();
        if (!band.decorations.empty()) plan.rowDecorations_[rowStart] = std::move(band.decorations);
        if (band.atomic || band.text.empty()) {
            int sourceStart = std::max(0, band.sourceEnd);
            for (const auto& unit : band.text) {
                plan.text_ += unit.text;
                if (unit.sourceRange.isValid()) sourceStart = std::min(sourceStart, unit.sourceRange.start);
            }
            sourceEnd = std::max(sourceEnd, band.sourceEnd);
            cost += band.cost;
            plan.units_.push_back({{0, band.rect.y, plan.width_, band.rect.height}, band.rect.y, band.rect.y + band.rect.height, cost, sourceEnd, plan.text_.size(), rowStart, true, sourceStart});
        } else {
            for (const auto& unit : band.text) {
                plan.text_ += unit.text;
                sourceEnd = std::max(sourceEnd, unit.sourceRange.end);
                cost += 1.0;
                plan.units_.push_back({unit.rect, band.rect.y, band.rect.y + band.rect.height, cost, sourceEnd, plan.text_.size(), rowStart, false, unit.sourceRange.start});
            }
        }
    }
    return plan;
}

PlaybackFrame PlaybackPlan::frame(double progress, int resumeSource, bool includeText) const {
    PlaybackFrame result;
    result.total = units_.empty() ? 0.0 : units_.back().end;
    if (!std::isfinite(progress)) progress = progress > 0 ? result.total : 0.0;
    result.progress = std::max(0.0, std::min(progress, result.total));
    if (resumeSource >= 0) {
        auto next = std::upper_bound(units_.begin(), units_.end(), resumeSource, [](int offset, const Unit& unit) { return offset < unit.sourceEnd; });
        // An already-visible atomic row may grow between append publications; keep that row visible.
        if (next != units_.end() && next->wholeRow && next->sourceStart >= 0 && next->sourceStart < resumeSource) ++next;
        if (next != units_.begin()) result.progress = std::max(result.progress, (next - 1)->end);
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
    if (next == units_.end() || next->rowStart != last.rowStart || last.wholeRow) {
        result.clips.push_back({0, 0, width_, result.contentHeight});
    } else {
        if (last.rowTop > 0) result.clips.push_back({0, 0, width_, last.rowTop});
        const auto decorations = rowDecorations_.find(last.rowStart);
        if (decorations != rowDecorations_.end()) result.clips.insert(result.clips.end(), decorations->second.begin(), decorations->second.end());
        for (size_t i = last.rowStart; i < static_cast<size_t>(next - units_.begin()); ++i) result.clips.push_back(units_[i].rect);
    }
    return result;
}

} // namespace md
