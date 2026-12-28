//
//  SelectionResolver.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "SelectionResolver.h"

#include "TextGeometry.h"
#include "RenderSnapshot.h"
#include "TextBoundary.h"
#include "UnicodeUtil.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <unordered_map>

namespace md {
namespace {

using textgeometry::TextGeometryUnit;
using textgeometry::contiguousDecodedText;
using textgeometry::rectArea;
using textgeometry::graphemeRanges;
using textgeometry::collectUnits;
using textgeometry::isSelectable;

SourceRange documentRange(const TextGeometryUnit& unit) {
    return unit.markdownRegion ? unit.markdownRegion->ownerRange : unit.sourceRange;
}

struct SelectionTextIndex {
    std::string text;
    std::vector<size_t> wordBreaks;
    std::vector<size_t> graphemeBreaks;
};

bool isWhitespace(int32_t codePoint) {
    if (codePoint == ' ' || codePoint == '\t' || codePoint == '\n' || codePoint == '\r') return true;
    const std::string category = unicodeCategory(codePoint);
    return !category.empty() && category.front() == 'Z';
}

double verticalDistance(const FrameRect& rect, double y) {
    if (y < rect.y) return rect.y - y;
    if (y > rect.y + rect.height) return y - rect.y - rect.height;
    return 0.0;
}

double horizontalDistance(const FrameRect& rect, double x) {
    if (x < rect.x) return rect.x - x;
    if (x > rect.x + rect.width) return x - rect.x - rect.width;
    return 0.0;
}

bool sameVisualBand(const FrameRect& left, const FrameRect& right) {
    const double smallerHeight = std::min(left.height, right.height);
    const double largerHeight = std::max(left.height, right.height);
    if (smallerHeight <= 0.0 || largerHeight > smallerHeight * 2.0) return false;
    const double overlap = std::min(left.y + left.height, right.y + right.height) - std::max(left.y, right.y);
    return overlap >= smallerHeight * 0.5;
}

size_t unitAtPoint(const std::vector<TextGeometryUnit>& units, const EventPoint& point, bool clampToContent) {
    if (!std::isfinite(point.x()) || !std::isfinite(point.y())) return units.size();
    // An image is atomic, including when taller than the surrounding text line.
    size_t image = units.size();
    for (size_t i = 0; i < units.size(); ++i) {
        const auto& unit = units[i];
        if (unit.attachment && point.x() >= unit.rect.x && point.x() <= unit.rect.x + unit.rect.width &&
            point.y() >= unit.rect.y && point.y() <= unit.rect.y + unit.rect.height &&
            (image == units.size() || rectArea(unit.rect) < rectArea(units[image].rect))) image = i;
    }
    if (image < units.size()) return image;
    size_t lineSeed = units.size();
    double nearestVerticalDistance = std::numeric_limits<double>::max();
    double seedHeight = std::numeric_limits<double>::max();
    double seedArea = std::numeric_limits<double>::max();
    for (size_t index = 0; index < units.size(); ++index) {
        const FrameRect& rect = units[index].rect;
        const double distance = verticalDistance(rect, point.y());
        const double area = rectArea(rect);
        if (distance < nearestVerticalDistance - 0.5 || (std::abs(distance - nearestVerticalDistance) <= 0.5 && rect.height < seedHeight - 0.5) ||
            (std::abs(distance - nearestVerticalDistance) <= 0.5 && std::abs(rect.height - seedHeight) <= 0.5 && area < seedArea)) {
            lineSeed = index;
            nearestVerticalDistance = distance;
            seedHeight = rect.height;
            seedArea = area;
        }
    }
    if (lineSeed >= units.size() || (!clampToContent && nearestVerticalDistance > std::max(8.0, units[lineSeed].rect.height))) return units.size();

    size_t match = units.size();
    double nearestHorizontalDistance = std::numeric_limits<double>::max();
    double matchArea = std::numeric_limits<double>::max();
    const TextGeometryUnit& seed = units[lineSeed];
    for (size_t index = 0; index < units.size(); ++index) {
        const TextGeometryUnit& unit = units[index];
        if (unit.blockContainerId != seed.blockContainerId || !sameVisualBand(unit.rect, seed.rect)) continue;
        const double distance = horizontalDistance(unit.rect, point.x());
        const double area = rectArea(unit.rect);
        if (distance < nearestHorizontalDistance - 0.5 || (std::abs(distance - nearestHorizontalDistance) <= 0.5 && area < matchArea)) {
            match = index;
            nearestHorizontalDistance = distance;
            matchArea = area;
        }
    }
    return match;
}

std::string whitespaceGap(const std::string& documentText, int start, int end) {
    if (start < 0 || end <= start || static_cast<size_t>(start) >= documentText.size()) return {};
    const size_t safeEnd = std::min(documentText.size(), static_cast<size_t>(end));
    const std::string gap = documentText.substr(static_cast<size_t>(start), safeEnd - static_cast<size_t>(start));
    std::string result;
    for (const UnicodeCodePoint& codePoint : decodeUtf8(gap)) {
        if (isWhitespace(codePoint.value)) result.append(gap, codePoint.offset, codePoint.length);
    }
    return result;
}

SelectionTextIndex buildTextIndex(std::vector<TextGeometryUnit>& units, const std::string& documentText) {
    SelectionTextIndex index;
    int previousEnd = -1;
    int previousBoundaryId = -1;
    const TextGeometryUnit* previous = nullptr;
    for (TextGeometryUnit& unit : units) {
        const bool changedRegion = previous && previous->markdownRegion != unit.markdownRegion;
        if (changedRegion) { previousEnd = -1; index.text += "\n\n"; }
        const bool crossedStructuralBoundary = previousEnd >= 0 && unit.structuralBoundaryId != previousBoundaryId && (unit.structuralBoundaryId >= 0 || previousBoundaryId >= 0);
        if (crossedStructuralBoundary) index.text.push_back(' ');
        else if (previousEnd >= 0 && unit.sourceRange.start >= previousEnd && !contiguousDecodedText(previous, unit)) index.text += whitespaceGap(unit.markdownRegion ? unit.markdownRegion->source : documentText, previousEnd, unit.sourceRange.start);
        unit.logicalStart = index.text.size();
        index.text += unit.attachment ? "\xEF\xBF\xBC" : unit.text;
        unit.logicalEnd = index.text.size();
        previousEnd = std::max(previousEnd, unit.sourceRange.end);
        previousBoundaryId = unit.structuralBoundaryId;
        previous = &unit;
    }
    // A user-perceived grapheme can span font/style runs. Cache boundaries of
    // logical text once, rather than treating each geometry unit as atomic.
    index.graphemeBreaks.push_back(0);
    for (const auto& range : graphemeRanges(index.text)) index.graphemeBreaks.push_back(range.second);
    index.wordBreaks.push_back(0);
    for (const TextBoundary& boundary : collectWordBreaksUtf8(index.text)) {
        if (boundary.strength == TextBoundaryStrength::Allow) index.wordBreaks.push_back(boundary.offset);
    }
    if (index.wordBreaks.back() != index.text.size()) index.wordBreaks.push_back(index.text.size());
    for (const auto& unit : units) if (unit.attachment) {
        index.wordBreaks.push_back(unit.logicalStart); index.wordBreaks.push_back(unit.logicalEnd);
    }
    std::sort(index.wordBreaks.begin(), index.wordBreaks.end());
    index.wordBreaks.erase(std::unique(index.wordBreaks.begin(), index.wordBreaks.end()), index.wordBreaks.end());
    return index;
}

std::pair<size_t, size_t> expandedRange(const std::vector<TextGeometryUnit>& units, size_t unitIndex, const SelectionTextIndex& textIndex, SelectionGranularity granularity) {
    if (unitIndex >= units.size()) return {unitIndex, unitIndex};
    const TextGeometryUnit& target = units[unitIndex];
    if (target.attachment) return {unitIndex, unitIndex};
    const auto& breaks = granularity == SelectionGranularity::Grapheme ? textIndex.graphemeBreaks : textIndex.wordBreaks;
    const auto afterStart = std::upper_bound(breaks.begin(), breaks.end(), target.logicalStart);
    const size_t wordStart = afterStart == breaks.begin() ? 0 : *std::prev(afterStart);
    const auto atEnd = std::lower_bound(breaks.begin(), breaks.end(), target.logicalEnd);
    const size_t wordEnd = atEnd == breaks.end() ? textIndex.text.size() : *atEnd;
    size_t first = unitIndex;
    size_t last = unitIndex;
    while (first > 0 && units[first - 1].structuralBoundaryId == target.structuralBoundaryId && units[first - 1].logicalEnd > wordStart) --first;
    while (last + 1 < units.size() && units[last + 1].structuralBoundaryId == target.structuralBoundaryId && units[last + 1].logicalStart < wordEnd) ++last;
    return {first, last};
}

bool overlaps(SourceRange left, SourceRange right) {
    return left.isValid() && right.isValid() && left.start < right.end && right.start < left.end;
}

using UnitReferences = std::vector<const TextGeometryUnit*>;

UnitReferences referencedUnits(std::vector<TextGeometryUnit>::const_iterator first, std::vector<TextGeometryUnit>::const_iterator last) {
    UnitReferences result;
    result.reserve(static_cast<size_t>(last - first));
    for (; first != last; ++first) result.push_back(&*first);
    return result;
}

std::string selectedText(const UnitReferences& units, const std::string& documentText) {
    std::string result;
    int previousEnd = -1;
    int previousBoundaryId = -1;
    const TextGeometryUnit* previous = nullptr;
    for (const TextGeometryUnit* entry : units) {
        const auto& unit = *entry;
        const bool changedRegion = previous && previous->markdownRegion != unit.markdownRegion;
        if (changedRegion) { previousEnd = -1; result += "\n\n"; }
        const bool crossedStructuralBoundary = previousEnd >= 0 && unit.structuralBoundaryId != previousBoundaryId && (unit.structuralBoundaryId >= 0 || previousBoundaryId >= 0);
        if (crossedStructuralBoundary) {
            result.push_back(' ');
        } else if (previousEnd >= 0 && unit.sourceRange.start >= previousEnd && !contiguousDecodedText(previous, unit)) {
            result += whitespaceGap(unit.markdownRegion ? unit.markdownRegion->source : documentText, previousEnd, unit.sourceRange.start);
        }
        if (unit.sourceRange.end <= previousEnd && !unit.mappedSource) continue;
        result += unit.text;
        previousEnd = std::max(previousEnd, unit.sourceRange.end);
        previousBoundaryId = unit.structuralBoundaryId;
        previous = &unit;
    }
    return result;
}

bool sameVisualLine(const SelectionFragment& fragment, const TextGeometryUnit& unit) {
    if (fragment.blockContainerId != unit.blockContainerId) return false;
    if (fragment.baseline > 0.0 && unit.baseline > 0.0) {
        const double tolerance = std::max(1.5, std::min(fragment.rect.height, unit.rect.height) * 0.15);
        return std::abs(fragment.baseline - unit.baseline) <= tolerance;
    }
    return sameVisualBand(fragment.rect, unit.rect);
}

std::vector<SelectionFragment> mergedFragments(UnitReferences units) {
    std::stable_sort(units.begin(), units.end(), [](const TextGeometryUnit* a, const TextGeometryUnit* b) {
        const auto& left = *a; const auto& right = *b;
        if (left.blockContainerId != right.blockContainerId) return left.blockContainerId < right.blockContainerId;
        if (left.baseline > 0.0 && right.baseline > 0.0 && std::abs(left.baseline - right.baseline) > 1.0) return left.baseline < right.baseline;
        if (std::abs(left.rect.y - right.rect.y) > 1.0 && !sameVisualBand(left.rect, right.rect)) return left.rect.y < right.rect.y;
        return left.rect.x < right.rect.x;
    });
    std::vector<SelectionFragment> result;
    bool previousAttachment = false;
    for (const TextGeometryUnit* entry : units) {
        const auto& unit = *entry;
        if (!result.empty() && !previousAttachment && !unit.attachment && sameVisualLine(result.back(), unit)) {
            SelectionFragment& current = result.back();
            const double currentRight = current.rect.x + current.rect.width;
            const double gap = unit.rect.x - currentRight;
            if (gap <= 1.0) {
                const double left = std::min(current.rect.x, unit.rect.x);
                const double right = std::max(currentRight, unit.rect.x + unit.rect.width);
                const double top = std::min(current.rect.y, unit.rect.y);
                const double bottom = std::max(current.rect.y + current.rect.height, unit.rect.y + unit.rect.height);
                current.rect = {left, top, right - left, bottom - top};
                current.sourceRange.start = std::min(current.sourceRange.start, unit.sourceRange.start);
                current.sourceRange.end = std::max(current.sourceRange.end, unit.sourceRange.end);
                continue;
            }
        }
        previousAttachment = unit.attachment;
        result.push_back({unit.rect, unit.sourceRange, unit.blockContainerId, unit.baseline, unit.lineIndex});
    }
    return result;
}

SelectionPosition positionForBoundary(const TextGeometryUnit& unit, bool startBoundary) {
    SelectionPosition position;
    position.sourceOffset = startBoundary ? documentRange(unit).start : documentRange(unit).end;
    if (unit.markdownRegion) {
        position.sourceRegionIdentifier = unit.markdownRegion->identifier;
        position.sourceRegionOffset = startBoundary ? unit.sourceRange.start : unit.sourceRange.end;
    }
    position.affinity = startBoundary ? TextAffinity::Downstream : TextAffinity::Upstream;
    position.blockContainerId = unit.blockContainerId;
    position.rightToLeft = unit.direction == TextDirection::RightToLeft;
    const bool useRightEdge = startBoundary == position.rightToLeft;
    const double x = useRightEdge ? unit.rect.x + unit.rect.width : unit.rect.x;
    position.caretRect = {x - 1.0, unit.rect.y, 2.0, unit.rect.height};
    return position;
}

} // namespace

struct SelectionResolver::Data {
    std::vector<TextGeometryUnit> units;
    std::string documentText;
    SelectionTextIndex textIndex;

    Data(const RenderSnapshot& layout, const std::string& source) : units(collectUnits(layout, std::numeric_limits<double>::infinity(), true)), documentText(source), textIndex(buildTextIndex(units, documentText)) {}
};

SelectionResolver::SelectionResolver(const RenderSnapshot& layout, const std::string& documentText) : data_(std::make_shared<const Data>(layout, documentText)) {}

SelectionSnapshot SelectionResolver::selectAll(const RenderSnapshot& layout, const std::string& documentText) {
    return SelectionResolver(layout, documentText).selectAll();
}

SelectionSnapshot SelectionResolver::selectAll() const {
    const auto& units = data_->units;
    SelectionSnapshot result;
    if (units.empty()) return result;
    result.sourceRange = {documentRange(units.front()).start, documentRange(units.back()).end};
    result.startPosition = positionForBoundary(units.front(), true);
    result.endPosition = positionForBoundary(units.back(), false);
    auto selected = referencedUnits(units.begin(), units.end());
    result.selectedText = selectedText(selected, data_->documentText);
    result.fragments = mergedFragments(std::move(selected));
    return result;
}

TextSummary SelectionResolver::summarize(const RenderSnapshot& layout, const std::string& documentText, size_t lineLimit) {
    struct Row { double top, bottom; };
    std::vector<Row> rows;
    for (const auto& item : layout.fragments()) {
        if (item.isContainerChrome) continue;
        const bool attachment = item.type == FrameTypeCustomView;
        const bool blankCode = (item.type == FrameTypeLine || (item.type == FrameTypeText && item.textData().text.empty())) && isCodeSemantic(item.semantic);
        if ((!isSelectable(item) && !attachment && !blankCode) || item.rect.height <= 0.0) continue;
        rows.push_back({item.rect.y, item.rect.y + item.rect.height});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& left, const Row& right) {
        if (left.top != right.top) return left.top < right.top;
        return left.bottom < right.bottom;
    });
    size_t lineCount = 0;
    // A vertical band stays whole when text and tall attachments overlap.
    for (size_t index = 0; index < rows.size(); ++index) {
        const Row row = rows[index];
        const bool sameLine = lineCount > 0 && row.top < rows[lineCount - 1].bottom - 0.01;
        if (sameLine) {
            auto& line = rows[lineCount - 1];
            line.top = std::min(line.top, row.top);
            line.bottom = std::max(line.bottom, row.bottom);
        } else {
            rows[lineCount++] = row;
        }
    }
    rows.resize(lineCount);
    TextSummary summary;
    summary.lineCount = rows.size();
    summary.truncated = lineLimit > 0 && lineLimit < rows.size();
    summary.contentHeight = summary.truncated ? std::min(layout.layoutHeight(), rows[lineLimit - 1].bottom) : layout.layoutHeight();
    auto units = collectUnits(layout, summary.contentHeight);
    for (const auto& item : layout.fragments()) {
        if (item.type != FrameTypeCustomView || item.rect.y + item.rect.height > summary.contentHeight + 0.01 || item.rect.width <= 0 || !item.sourceRange.isValid()) continue;
        const auto& label = item.interactionData().accessibilityLabel.empty() ? item.textData().text : item.interactionData().accessibilityLabel;
        if (label.empty()) continue;
        TextGeometryUnit unit;
        unit.text = label;
        unit.rect = item.rect;
        unit.sourceRange = item.sourceRange;
        unit.blockContainerId = item.blockContainerId();
        unit.nodeId = item.nodeId;
        unit.attachment = true;
        units.push_back(std::move(unit));
    }
    std::unordered_map<std::string, FrameRect> viewports;
    for (const auto& host : layout.blockContainerPlacements()) viewports.emplace(host.identifier, host.viewport);
    units.erase(std::remove_if(units.begin(), units.end(), [&](const TextGeometryUnit& unit) {
        if (unit.blockContainerId.empty()) return false;
        const auto host = viewports.find(unit.blockContainerId);
        if (host == viewports.end()) return true;
        const auto& viewport = host->second;
        if (unit.attachment) return unit.rect.x >= viewport.x + viewport.width || unit.rect.x + unit.rect.width <= viewport.x;
        return unit.rect.x < viewport.x - 0.01 || unit.rect.x + unit.rect.width > viewport.x + viewport.width + 0.01;
    }), units.end());
    std::stable_sort(units.begin(), units.end(), [](const TextGeometryUnit& left, const TextGeometryUnit& right) {
        if (documentRange(left).start != documentRange(right).start) return documentRange(left).start < documentRange(right).start;
        if (left.markdownRegion != right.markdownRegion) return left.paintOrder < right.paintOrder;
        if (left.sourceRange.start != right.sourceRange.start) return left.sourceRange.start < right.sourceRange.start;
        if (left.sourceRange.end != right.sourceRange.end) return left.sourceRange.end < right.sourceRange.end;
        return left.decodedTextOffset < right.decodedTextOffset;
    });
    summary.text = selectedText(referencedUnits(units.begin(), units.end()), documentText);
    return summary;
}

std::vector<SelectionSnapshot> SelectionResolver::findText(const RenderSnapshot& layout, const std::string& documentText, const std::string& query, bool caseSensitive, size_t limit) {
    if (query.empty() || limit == 0) return {};
    return SelectionResolver(layout, documentText).findText(query, caseSensitive, limit);
}

std::vector<SelectionSnapshot> SelectionResolver::findText(const std::string& query, bool caseSensitive, size_t limit) const {
    std::vector<SelectionSnapshot> results;
    if (query.empty() || limit == 0) return results;
    for (const auto& point : decodeUtf8(query)) if (!point.valid) return results;
    const auto normalize = [caseSensitive](const std::string& text) { return caseSensitive ? normalizeUtf8(text, UnicodeNormalizationForm::NFC) : caseFoldUtf8(text); };
    const std::string needle = normalize(query);
    if (needle.empty()) return results;
    const auto& units = data_->units;
    if (units.empty()) return results;
    const auto& index = data_->textIndex;
    struct SearchSpan { size_t start, end, logicalStart, logicalEnd; };
    std::vector<SearchSpan> spans;
    std::string text;
    for (const auto& range : graphemeRanges(index.text)) {
        const auto start = text.size();
        text += normalize(index.text.substr(range.first, range.second - range.first));
        if (text.size() > start) spans.push_back({start, text.size(), range.first, range.second});
    }
    limit = std::min(limit, size_t(10000));
    for (size_t offset = 0; results.size() < limit;) {
        const auto found = text.find(needle, offset);
        if (found == std::string::npos) break;
        const auto matchEnd = found + needle.size();
        offset = found + 1;
        const auto firstSpan = std::lower_bound(spans.begin(), spans.end(), found, [](const SearchSpan& span, size_t position) { return span.start < position; });
        const auto lastSpan = std::lower_bound(spans.begin(), spans.end(), matchEnd, [](const SearchSpan& span, size_t position) { return span.end < position; });
        if (firstSpan == spans.end() || lastSpan == spans.end() || firstSpan->start != found || lastSpan->end != matchEnd) continue;
        const size_t start = firstSpan->logicalStart, end = lastSpan->logicalEnd;
        const auto first = std::lower_bound(units.begin(), units.end(), start, [](const TextGeometryUnit& unit, size_t position) { return unit.logicalEnd <= position; });
        const auto last = std::lower_bound(first, units.end(), end, [](const TextGeometryUnit& unit, size_t position) { return unit.logicalStart < position; });
        if (first == last) continue;
        bool sameContainer = true;
        for (auto unit = first; unit != last; ++unit) {
            if (unit->attachment || unit->structuralBoundaryId != first->structuralBoundaryId || unit->blockContainerId != first->blockContainerId) { sameContainer = false; break; }
        }
        if (!sameContainer) continue;
        SelectionSnapshot result;
        result.sourceRange = documentRange(*first);
        for (auto unit = first; unit != last; ++unit) {
            result.sourceRange.start = std::min(result.sourceRange.start, documentRange(*unit).start);
            result.sourceRange.end = std::max(result.sourceRange.end, documentRange(*unit).end);
        }
        result.selectedText = index.text.substr(start, end - start);
        result.startPosition = positionForBoundary(*first, true);
        result.endPosition = positionForBoundary(*std::prev(last), false);
        result.fragments = mergedFragments(referencedUnits(first, last));
        results.push_back(std::move(result));
        offset = matchEnd;
    }
    return results;
}

SelectionSnapshot SelectionResolver::resolve(const RenderSnapshot& layout, const std::string& documentText, const EventPoint& anchorPoint, const EventPoint& focusPoint, SelectionGranularity granularity) {
    return SelectionResolver(layout, documentText).resolve(anchorPoint, focusPoint, granularity);
}

SelectionSnapshot SelectionResolver::resolve(const EventPoint& anchorPoint, const EventPoint& focusPoint, SelectionGranularity granularity, bool clampToContent) const {
    SelectionSnapshot result;
    const auto& units = data_->units;
    const auto& textIndex = data_->textIndex;
    const size_t anchorIndex = unitAtPoint(units, anchorPoint, clampToContent);
    const size_t focusIndex = unitAtPoint(units, focusPoint, clampToContent);
    if (anchorIndex >= units.size() || focusIndex >= units.size()) return result;

    const auto anchorRange = expandedRange(units, anchorIndex, textIndex, granularity);
    const auto focusRange = expandedRange(units, focusIndex, textIndex, granularity);
    size_t first = std::min(anchorRange.first, focusRange.first);
    size_t last = std::max(anchorRange.second, focusRange.second);
    if (first >= units.size() || last >= units.size()) return result;

    const auto sameAtomicSource = [](const TextGeometryUnit& left, const TextGeometryUnit& right) {
        return left.markdownRegion == right.markdownRegion && left.mappedSource && right.mappedSource && left.sourceRange.start == right.sourceRange.start &&
            left.sourceRange.end == right.sourceRange.end && left.blockContainerId == right.blockContainerId;
    };
    while (first > 0 && sameAtomicSource(units[first - 1], units[first])) --first;
    while (last + 1 < units.size() && sameAtomicSource(units[last], units[last + 1])) ++last;

    result.backward = focusIndex < anchorIndex;
    result.sourceRange = {documentRange(units[first]).start, documentRange(units[last]).end};
    result.startPosition = positionForBoundary(units[first], true);
    result.endPosition = positionForBoundary(units[last], false);
    UnitReferences selected;
    selected.reserve(last - first + 1);
    for (size_t index = first; index <= last; ++index) selected.push_back(&units[index]);
    result.selectedText = selectedText(selected, data_->documentText);
    result.fragments = mergedFragments(std::move(selected));
    return result;
}

} // namespace md
