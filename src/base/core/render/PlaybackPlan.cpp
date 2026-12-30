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
#include "DiagnosticTrace.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace md {

using PlaybackScratch = textgeometry::PlaybackGeometryUnit;
using textgeometry::isSelectable;

namespace {

// A fallback font can put an accent in another shaped run, sometimes with a
// nonzero advance. Keep that Unicode grapheme atomic without changing layout
// or splitting a larger shaping cluster. Table cells remain separate scopes.
void joinGraphemes(std::vector<size_t>& indices, std::vector<PlaybackScratch>& units) {
    // Compact indices in place. Each unit belongs to one row, so joining a
    // grapheme can update its first unit without relocating any geometry.
    size_t kept = 0;
    for (size_t begin = 0; begin < indices.size();) {
        size_t end = begin + 1;
        while (end < indices.size() && !units[indices[begin]].attachment && !units[indices[end]].attachment &&
               units[indices[end]].structuralBoundaryId == units[indices[begin]].structuralBoundaryId &&
               units[indices[end]].markdownRegion == units[indices[begin]].markdownRegion) ++end;
        std::string text;
        for (size_t i = begin; i < end; ++i) text += units[indices[i]].text;
        const auto graphemes = textgeometry::graphemeRanges(text);
        size_t offset = 0, boundary = 0;
        bool separate = true;
        for (size_t i = begin; i < end; ++i) {
            auto& unit = units[indices[i]];
            offset += unit.text.size();
            if (separate) indices[kept++] = indices[i];
            else {
                auto& previous = units[indices[kept - 1]];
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
    indices.resize(kept);
}

} // namespace

void PlaybackPlan::RowIndex::prepare(const RowIndex* previous, size_t prefix, size_t expected) {
    pages_.reserve(expected / capacity);
    if (!previous || !prefix) return;
    const size_t full = prefix / capacity;
    pages_.insert(pages_.end(), previous->pages_.begin(), previous->pages_.begin() + full);
    // A partial page can end inside a previously sealed page.
    for (size_t i = full * capacity; i < prefix; ++i) append((*previous)[i], expected);
}

void PlaybackPlan::RowIndex::append(RowEntry entry, size_t expected) {
    if (tail_.empty() && expected > size()) tail_.reserve(std::min(size_t(capacity), expected - size()));
    tail_.push_back(std::move(entry));
    if (tail_.size() == capacity) {
        pages_.push_back(std::make_shared<const Page>(std::move(tail_)));
        tail_.clear();
    }
}

PlaybackPlan PlaybackPlan::build(const RenderSnapshot& layout, const PlaybackPlan* previous, double reusableBottom, int reusableSourceEnd) {
    textgeometry::PlaybackBuildScratch scratch;
    return buildWithScratch(layout, previous, reusableBottom, reusableSourceEnd, scratch);
}

PlaybackPlan PlaybackPlan::buildWithScratch(const RenderSnapshot& layout, const PlaybackPlan* previous, double reusableBottom,
                                             int reusableSourceEnd, textgeometry::PlaybackBuildScratch& scratch) {
    struct Reset {
        textgeometry::PlaybackBuildScratch& value;
        ~Reset() { value.reset(); }
    } reset{scratch};
    PlaybackPlan plan;
    plan.width_ = layout.layoutWidth();
    plan.height_ = layout.layoutHeight();
    plan.paintWidth_ = plan.width_;
    for (const auto& block : layout.blockContainerPlacements()) {
        if (block.kind != BlockContainerKind::CodeBlock && block.kind != BlockContainerKind::Table) continue;
        const double width = block.viewport.width;
        if (block.identifier.empty() || !std::isfinite(width) || width <= 0) continue;
        const double offset = block.rightToLeft ? std::max(0.0, block.content.width - width) : 0.0;
        plan.blockViewports_[block.identifier] = {block.identifier,
            block.viewport.x + offset + std::max(0.0, std::min(block.pinnedLeadingWidth, width)),
            block.viewport.x + offset + width};
    }
#if MARKLINE_STREAM_PROFILING_ENABLED
    diagnostics::StreamWorkScope collectWork(diagnostics::StreamWorkStage::PlaybackCollect);
#endif
    size_t sharedRows = 0;
    double minimumTop = -std::numeric_limits<double>::infinity();
    if (previous && previous->width_ == plan.width_ && reusableBottom > 0 && reusableSourceEnd > 0) {
        for (size_t i = 0; i < previous->rows_.size(); ++i) {
            const auto& row = previous->rows_[i];
            if (row.data->top >= reusableBottom) break;
            if (row.data->bottom - rowOverlapTolerance > reusableBottom || row.sourceEnd > reusableSourceEnd) {
                sharedRows = 0;
                break;
            }
            ++sharedRows;
        }
        if (sharedRows) minimumTop = reusableBottom;
    }
    const auto& fragments = layout.fragments();
    const auto isAttachment = [minimumTop](const auto& item) {
        return item.type == FrameTypeCustomView && !item.isContainerChrome && item.rect.y >= minimumTop;
    };
    // Completed rows in a local foreground mask must include scrollable text
    // beyond the host viewport, not just the currently visible columns.
    size_t attachments = 0;
    fragments.visitRuns([&](const auto& metrics, size_t first, size_t end) {
        plan.paintWidth_ = std::max(plan.paintWidth_, metrics.right);
        if (!metrics.attachments || metrics.lastTop < minimumTop) return;
        for (size_t i = first; i < end; ++i) if (isAttachment(fragments[i])) ++attachments;
    });
    textgeometry::collectPlaybackUnits(layout, minimumTop, attachments, scratch);
    auto& textUnits = scratch.units;
#if MARKLINE_STREAM_PROFILING_ENABLED
    collectWork.finish();
    diagnostics::StreamWorkScope rowsWork(diagnostics::StreamWorkStage::PlaybackRows);
#endif
    fragments.visitRuns([&](const auto& metrics, size_t first, size_t end) {
        if (!metrics.attachments || metrics.lastTop < minimumTop) return;
        for (size_t i = first; i < end; ++i) {
            const auto& item = fragments[i];
            if (!isAttachment(item)) continue;
            PlaybackScratch unit;
            unit.rect = item.rect;
            unit.attachment = true;
            unit.sourceRange = item.sourceRange;
            unit.text = item.interactionData().accessibilityLabel;
            textUnits.push_back(std::move(unit));
        }
    });
    struct Row { FrameRect rect; bool atomic = false; std::vector<size_t> unitIndices; int sourceEnd = 0; double cost = 1.0; std::vector<FrameRect> decorations; std::string blockContainerId; };
    std::vector<Row> rows;
    fragments.visitRuns([&](const auto& metrics, size_t first, size_t end) {
        if (metrics.lastTop < minimumTop) return;
        for (size_t i = first; i < end; ++i) {
            const auto& item = fragments[i];
            if (item.rect.y < minimumTop) continue;
            // Line numbers reveal with their code row but must not anchor progress to the whole block.
            if (item.semantic == RenderSemantic::CodeLineNumber || item.isContainerChrome) continue;
            const bool tableCell = item.type == FrameTypeTableCell;
            const bool attachment = item.type == FrameTypeCustomView;
            const bool code = (item.type == FrameTypeText || item.type == FrameTypeInline || item.type == FrameTypeLine) && item.semantic == RenderSemantic::CodeBlock;
            const bool rule = item.type == FrameTypeRule && item.semantic == RenderSemantic::HorizontalRule;
            if ((!isSelectable(item) && !tableCell && !attachment && !code && !rule) || item.rect.height <= 0.0) continue;
            // Glyph-bearing code and cells use the same cluster pacing as prose.
            // Empty code rows take one step; attachments/rules remain atomic.
            rows.push_back({item.rect, (attachment && item.blockContainerId().empty()) || rule, {}, std::max(0, item.markdownRegion ? item.markdownRegion->ownerRange.end : item.sourceRange.end), attachment || rule ? 4.0 : 1.0, {}, item.blockContainerId()});
        }
    });
    const auto rowOrder = [](const Row& a, const Row& b) { return a.rect.y < b.rect.y; };
    if (!std::is_sorted(rows.begin(), rows.end(), rowOrder))
        std::stable_sort(rows.begin(), rows.end(), rowOrder);
    // Merge overlapping rows in place; never allocate a second row array.
    size_t bandCount = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        auto& row = rows[i];
        if (bandCount && row.rect.y < rows[bandCount - 1].rect.y + rows[bandCount - 1].rect.height - rowOverlapTolerance) {
            auto& band = rows[bandCount - 1];
            const double bottom = std::max(band.rect.y + band.rect.height, row.rect.y + row.rect.height);
            band.rect.height = bottom - band.rect.y;
            band.atomic = band.atomic || row.atomic;
            band.cost = std::max(band.cost, row.cost);
            band.sourceEnd = std::max(band.sourceEnd, row.sourceEnd);
        } else {
            if (i != bandCount) rows[bandCount] = std::move(row);
            ++bandCount;
        }
    }
    rows.resize(bandCount);
    auto& bands = rows;
#if MARKLINE_STREAM_PROFILING_ENABLED
    rowsWork.finish();
    diagnostics::StreamWorkScope assignWork(diagnostics::StreamWorkStage::PlaybackAssign);
#endif
    {
        // Keep geometry in one table; rows only store indices into that table.
        // All attachment insertion is complete before these indices are created.
        auto& destinations = scratch.order;
        auto& counts = scratch.candidates;
        destinations.clear();
        destinations.reserve(textUnits.size());
        counts.assign(bands.size(), 0);
        size_t hint = bands.size();
        for (const auto& unit : textUnits) {
            const double y = unit.rect.y + 0.01;
            size_t index = hint;
            // Reuse only a verified upper_bound interval. Embedded regions and
            // non-monotonic source/visual order fall back to the original search.
            const bool sameBand = hint < bands.size() && bands[hint].rect.y <= y &&
                (hint + 1 == bands.size() || y < bands[hint + 1].rect.y);
            if (!sameBand) {
                const auto next = std::upper_bound(bands.begin(), bands.end(), y,
                    [](double value, const Row& row) { return value < row.rect.y; });
                index = next == bands.begin() ? bands.size() : static_cast<size_t>(next - bands.begin() - 1);
            }
            hint = index;
            destinations.push_back(index);
            if (index < bands.size()) ++counts[index];
        }
        for (size_t index = 0; index < bands.size(); ++index) bands[index].unitIndices.reserve(counts[index]);
        for (size_t index = 0; index < textUnits.size(); ++index) {
            const size_t destination = destinations[index];
            if (destination < bands.size()) bands[destination].unitIndices.push_back(index);
        }
    }
    fragments.visitRuns([&](const auto& metrics, size_t first, size_t end) {
        if (bands.empty() || metrics.decorationBottom <= bands.front().rect.y) return;
        for (size_t i = first; i < end; ++i) {
            const auto& item = fragments[i];
            if (item.semantic != RenderSemantic::ListMarker && item.semantic != RenderSemantic::QuoteRule && item.semantic != RenderSemantic::CodeLineNumber) continue;
            auto band = std::upper_bound(bands.begin(), bands.end(), item.rect.y + 0.01, [](double y, const Row& row) { return y < row.rect.y; });
            if (band != bands.begin()) --band;
            for (; band != bands.end() && band->rect.y < item.rect.y + item.rect.height; ++band) {
                const double top = std::max(item.rect.y, band->rect.y);
                const double bottom = std::min(item.rect.y + item.rect.height, band->rect.y + band->rect.height);
                if (bottom > top) band->decorations.push_back({item.rect.x, top, item.rect.width, bottom - top});
            }
        }
    });
#if MARKLINE_STREAM_PROFILING_ENABLED
    assignWork.finish();
#endif
#if defined(DEBUG) && DEBUG
    plan.reusedRows_ = sharedRows;
#endif
    const size_t expectedRows = sharedRows + bands.size();
    plan.rows_.prepare(previous ? &previous->rows_ : nullptr, sharedRows, expectedRows);
    double totalCost = plan.rows_.empty() ? 0.0 : plan.rows_.back().end;
    int totalSourceEnd = plan.rows_.empty() ? 0 : plan.rows_.back().sourceEnd;
    const auto textOrder = [&textUnits](size_t left, size_t right) {
        const auto& a = textUnits[left];
        const auto& b = textUnits[right];
        if (a.sourceRange.start != b.sourceRange.start) return a.sourceRange.start < b.sourceRange.start;
        return a.decodedTextOffset < b.decodedTextOffset;
    };
    for (auto& band : bands) {
        // collectUnits already supplies source order in the common case. Preserve
        // stable ordering for mixed/embedded regions that still need a sort.
        if (!std::is_sorted(band.unitIndices.begin(), band.unitIndices.end(), textOrder))
            std::stable_sort(band.unitIndices.begin(), band.unitIndices.end(), textOrder);
        {
#if MARKLINE_STREAM_PROFILING_ENABLED
            const diagnostics::StreamWorkScope graphemeWork(diagnostics::StreamWorkStage::PlaybackGraphemes);
#endif
            // Fallback font runs can split a prose grapheme too. Preserve the
            // structural scope while sharing/reusing completed row data.
            joinGraphemes(band.unitIndices, textUnits);
        }
#if MARKLINE_STREAM_PROFILING_ENABLED
        const diagnostics::StreamWorkScope emitWork(diagnostics::StreamWorkStage::PlaybackEmit);
#endif
        auto row = std::make_shared<RowData>();
        row->top = band.rect.y;
        row->bottom = band.rect.y + band.rect.height;
        row->container = std::move(band.blockContainerId);
        row->decorations = std::move(band.decorations);
        row->wholeRow = band.atomic || band.unitIndices.empty();
        double cost = 0.0;
        int sourceEnd = 0;
        if (row->wholeRow) {
            int sourceStart = std::max(0, band.sourceEnd);
            for (size_t index : band.unitIndices) {
                const auto& unit = textUnits[index];
                row->text += unit.text;
                if (unit.sourceRange.isValid()) sourceStart = std::min(sourceStart, unit.sourceRange.start);
            }
            sourceEnd = std::max(0, band.sourceEnd);
            cost = band.cost;
            row->append({0, band.rect.y, plan.paintWidth_, band.rect.height}, 1, cost, sourceEnd,
                        sourceStart, false, false, !band.atomic && band.unitIndices.empty());
        } else {
            row->units.reserve(band.unitIndices.size());
            for (size_t index : band.unitIndices) {
                const auto& unit = textUnits[index];
                row->text += unit.text;
                sourceEnd = std::max(sourceEnd, unit.sourceRange.end);
                cost += unit.attachment ? 4.0 : 1.0;
                row->append(unit.rect, band.unitIndices.size(), cost, sourceEnd, unit.sourceRange.start,
                            unit.direction == TextDirection::RightToLeft, unit.attachment || bool(unit.markdownRegion));
            }
        }
        totalCost += cost;
        totalSourceEnd = std::max(totalSourceEnd, sourceEnd);
        plan.rows_.append({std::move(row), totalCost, totalSourceEnd}, expectedRows);
    }
    return plan;
}

double PlaybackPlan::advance(double progress, double budget, const std::vector<PlaybackViewport>& overrides, double* remainingBudget) const {
    if (remainingBudget) *remainingBudget = 0;
    const double total = rows_.empty() ? 0.0 : rows_.back().end;
    if (!std::isfinite(progress)) progress = progress > 0 ? total : 0.0;
    double cursor = std::max(0.0, std::min(progress, total));
    if (!std::isfinite(budget) || budget < 0) return cursor;
    for (size_t i = rows_.upperBound(cursor, &RowEntry::end); i < rows_.size(); ++i) {
        const auto& row = rows_[i];
        const auto& data = *row.data;
        const double base = row.end - data.units.back().end;
        const PlaybackViewport* viewport = nullptr;
        const auto fallback = blockViewports_.find(data.container);
        if (fallback != blockViewports_.end()) {
            viewport = &fallback->second;
            for (const auto& override : overrides) {
                if (override.blockContainerId == data.container && std::isfinite(override.left) &&
                    std::isfinite(override.right) && override.right >= override.left) { viewport = &override; break; }
            }
        }
        auto next = std::upper_bound(data.units.begin(), data.units.end(), cursor - base,
            [](double value, const Unit& unit) { return value < unit.end; });
        for (; next != data.units.end(); ++next) {
            const bool hidden = viewport && !data.wholeRow &&
                (next->x + next->width <= viewport->left || next->x >= viewport->right);
            if (!hidden) {
                const double cost = base + next->end - cursor;
                if (budget < cost) return cursor + budget;
                budget -= cost;
            }
            cursor = base + next->end;
        }
    }
    if (remainingBudget) *remainingBudget = budget;
    return cursor;
}

PlaybackFrame PlaybackPlan::frame(double progress, int resumeSource, bool includeText, int visualSourceStart) const {
    PlaybackFrame result;
    result.total = rows_.empty() ? 0.0 : rows_.back().end;
    if (!std::isfinite(progress)) progress = progress > 0 ? result.total : 0.0;
    result.progress = std::max(0.0, std::min(progress, result.total));
    if (resumeSource >= 0) {
        const size_t i = rows_.upperBound(resumeSource, &RowEntry::sourceEnd);
        double resumed = i ? rows_[i - 1].end : 0.0;
        if (i < rows_.size()) {
            const auto& data = *rows_[i].data;
            const double base = rows_[i].end - data.units.back().end;
            auto next = std::upper_bound(data.units.begin(), data.units.end(), resumeSource,
                [](int offset, const Unit& unit) { return offset < unit.sourceEnd; });
            // Keep an intersecting cluster visible when append extends it.
            if (next != data.units.end() && next->sourceStart >= 0 && next->sourceStart < resumeSource) ++next;
            if (next != data.units.begin()) resumed = base + (next - 1)->end;
        }
        result.progress = std::max(result.progress, resumed);
    }
    result.complete = result.progress >= result.total;
    const size_t nextRow = rows_.upperBound(result.progress, &RowEntry::end);
    size_t lastIndex = rows_.size();
    size_t shown = 0;
    if (nextRow < rows_.size()) {
        const auto& data = *rows_[nextRow].data;
        const double base = rows_[nextRow].end - data.units.back().end;
        const auto next = std::upper_bound(data.units.begin(), data.units.end(), result.progress - base,
            [](double value, const Unit& unit) { return value < unit.end; });
        result.nextProgress = base + (next == data.units.end() ? data.units.back().end : next->end);
        shown = static_cast<size_t>(next - data.units.begin());
        if (shown) lastIndex = nextRow;
    }
    if (!shown && nextRow) {
        lastIndex = nextRow - 1;
        shown = rows_[lastIndex].data->units.size();
    }
    const RowEntry* lastRow = lastIndex < rows_.size() ? &rows_[lastIndex] : nullptr;
    if (lastRow) {
        const auto& data = *lastRow->data;
        const auto& last = data.units[shown - 1];
        result.hasTrailingCaret = true;
        result.trailingRightToLeft = last.rightToLeft;
        result.trailingCaret = {last.blankLine ? 0.0 : (last.rightToLeft ? last.x : last.x + last.width),
            data.top, 0.0, data.bottom - data.top};
        result.trailingBlockContainerId = data.container;
    }
    if (lastRow && visualSourceStart != std::numeric_limits<int>::max()) {
        // Search the shared row index first; stable prefixes need no copying or scan.
        const size_t begin = rows_.upperBound(visualSourceStart, &RowEntry::sourceEnd);
        for (size_t i = begin; i <= lastIndex; ++i) {
            const auto& row = rows_[i];
            const auto& data = *row.data;
            if (data.wholeRow) continue;
            const double base = row.end - data.units.back().end;
            const auto end = i == lastIndex ? data.units.begin() + shown : data.units.end();
            const auto first = std::upper_bound(data.units.begin(), end, visualSourceStart,
                [](int source, const Unit& unit) { return source < unit.sourceEnd; });
            for (auto unit = first; unit != end; ++unit) {
                if (unit->attachment) continue;
                result.visualUnits.push_back({data.rectAt(static_cast<size_t>(unit - data.units.begin())),
                    unit->sourceStart, unit->sourceEnd, base + unit->end,
                    unit->rightToLeft, unit->attachment, data.container});
            }
        }
    }
    if (includeText) {
        // Match the original prefix format, including empty rows: a separator
        // is appended only after some text has already been emitted.
        for (size_t i = 0; i < rows_.size(); ++i) {
            const auto& row = rows_[i];
            if (!result.complete && i != lastIndex && row.end > result.progress) break;
            if (!result.text.empty()) result.text += '\n';
            const size_t length = !result.complete && i == lastIndex ? row.data->units[shown - 1].textEnd : row.data->text.size();
            result.text.append(row.data->text, 0, length);
            if (!result.complete && i == lastIndex) break;
        }
    }
    if (result.complete) {
        result.contentHeight = height_;
        result.sourceEnd = rows_.empty() ? 0 : rows_.back().sourceEnd;
        result.clips.push_back({0, 0, width_, height_});
        return result;
    }
    if (!lastRow) return result;
    const auto& data = *lastRow->data;
    const auto& last = data.units[shown - 1];
    const size_t index = lastIndex;
    result.sourceEnd = std::max(index ? rows_[index - 1].sourceEnd : 0, last.sourceEnd);
    result.rowTop = data.top;
    result.contentHeight = data.bottom;
    if (!data.container.empty()) {
        result.activeBlockContainerId = data.container;
        result.chromeClips.push_back({0, 0, width_, result.contentHeight});
    }
    if (shown == data.units.size() || data.wholeRow) {
        result.clips.push_back({0, 0, paintWidth_, result.contentHeight});
    } else {
        if (data.top > 0) result.clips.push_back({0, 0, paintWidth_, data.top});
        result.clips.insert(result.clips.end(), data.decorations.begin(), data.decorations.end());
        for (size_t i = 0; i < shown; ++i) result.clips.push_back(data.rectAt(i));
    }
    return result;
}

} // namespace md
