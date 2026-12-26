//
//  UnicodePositionMap.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "UnicodePositionMap.h"

#include "TextBoundary.h"
#include "UnicodeUtil.h"
#include "../../utils/adapters/LineBreak.h"

#include <algorithm>

namespace md {
namespace {

size_t utf16Width(int32_t codePoint) {
    return codePoint > 0xffff ? 2 : 1;
}

const UnicodeScalarPositionRecord* recordForUtf8(const UnicodePositionMap& map, size_t offset) {
    auto next = std::upper_bound(map.records.begin(), map.records.end(), offset,
        [](size_t value, const UnicodeScalarPositionRecord& record) { return value < record.utf8Start; });
    if (next == map.records.begin()) return nullptr;
    const auto& record = *--next;
    return offset < record.utf8End ? &record : nullptr;
}

const UnicodeScalarPositionRecord* recordForUtf16(const UnicodePositionMap& map, size_t offset) {
    auto next = std::upper_bound(map.records.begin(), map.records.end(), offset,
        [](size_t value, const UnicodeScalarPositionRecord& record) { return value < record.utf16Start; });
    if (next == map.records.begin()) return nullptr;
    const auto& record = *--next;
    return offset < record.utf16End ? &record : nullptr;
}

}

size_t UnicodePositionMap::utf8OffsetForUtf16(size_t offset, TextOffsetAffinity affinity, bool* exact) const {
    if (exact) *exact = offset <= utf16Units;
    if (offset >= utf16Units) return utf8Bytes;
    const auto* record = recordForUtf16(*this, offset);
    if (!record) {
        if (exact) *exact = false;
        return utf8Bytes;
    }
    const bool boundary = offset == record->utf16Start;
    if (exact) *exact = boundary;
    return boundary || affinity == TextOffsetAffinity::Leading ? record->utf8Start : record->utf8End;
}

size_t UnicodePositionMap::utf16OffsetForUtf8(size_t offset, TextOffsetAffinity affinity, bool* exact) const {
    if (exact) *exact = offset <= utf8Bytes;
    if (offset >= utf8Bytes) return utf16Units;
    const auto* record = recordForUtf8(*this, offset);
    if (!record) {
        if (exact) *exact = false;
        return utf16Units;
    }
    const bool boundary = offset == record->utf8Start;
    if (exact) *exact = boundary;
    return boundary || affinity == TextOffsetAffinity::Leading ? record->utf16Start : record->utf16End;
}

size_t UnicodePositionMap::utf8OffsetForScalar(size_t offset) const {
    if (offset >= scalarCount) return utf8Bytes;
    return records[offset].utf8Start;
}

SourceRange UnicodePositionMap::utf8RangeForGrapheme(size_t index) const {
    const auto first = std::lower_bound(records.begin(), records.end(), index,
        [](const UnicodeScalarPositionRecord& record, size_t value) { return record.graphemeIndex < value; });
    if (first == records.end() || first->graphemeIndex != index) return SourceRange();
    const auto end = std::upper_bound(first, records.end(), index,
        [](size_t value, const UnicodeScalarPositionRecord& record) { return value < record.graphemeIndex; });
    return {static_cast<int>(first->utf8Start), static_cast<int>((end - 1)->utf8End)};
}

PlatformTextRange UnicodePositionMap::platformRangeForUtf8(SourceRange range) const {
    PlatformTextRange output;
    output.sourceBytes = range;
    if (!range.isValid() || static_cast<size_t>(range.end) > utf8Bytes) return output;
    bool startExact = false;
    bool endExact = false;
    output.iosUtf16Start = utf16OffsetForUtf8(static_cast<size_t>(range.start), TextOffsetAffinity::Leading, &startExact);
    output.iosUtf16End = utf16OffsetForUtf8(static_cast<size_t>(range.end), TextOffsetAffinity::Trailing, &endExact);
    output.androidUtf16Start = output.iosUtf16Start;
    output.androidUtf16End = output.iosUtf16End;
    // Scalar and grapheme endpoints require exact byte boundaries. Preserve the
    // existing zero fields for endpoints inside a scalar (including invalid input).
    const auto* start = recordForUtf8(*this, static_cast<size_t>(range.start));
    if (start && start->utf8Start == static_cast<size_t>(range.start)) {
        output.scalarStart = start->scalarStart;
        output.graphemeStart = start->graphemeIndex;
    }
    const auto end = std::lower_bound(records.begin(), records.end(), static_cast<size_t>(range.end),
        [](const UnicodeScalarPositionRecord& record, size_t value) { return record.utf8End < value; });
    if (end != records.end() && end->utf8End == static_cast<size_t>(range.end)) {
        output.scalarEnd = end->scalarEnd;
        output.graphemeEnd = end->graphemeIndex + 1;
    }
    if (range.start == range.end && static_cast<size_t>(range.start) == utf8Bytes) {
        output.scalarStart = output.scalarEnd = scalarCount;
        output.graphemeStart = output.graphemeEnd = graphemeCount;
    }
    output.exact = startExact && endExact;
    return output;
}

bool UnicodePositionMap::ready() const {
    if (!validUtf8 || records.size() != scalarCount) return false;
    size_t previousByte = 0;
    size_t previousUtf16 = 0;
    for (const auto& record : records) {
        if (!record.valid || record.utf8Start != previousByte || record.utf16Start != previousUtf16 ||
            record.utf8End <= record.utf8Start || record.utf16End <= record.utf16Start) return false;
        previousByte = record.utf8End;
        previousUtf16 = record.utf16End;
    }
    return previousByte == utf8Bytes && previousUtf16 == utf16Units;
}

UnicodePositionMap UnicodePositionMap::build(const std::string& utf8) {
    UnicodePositionMap map;
    map.utf8Bytes = utf8.size();
    const std::vector<UnicodeCodePoint> codePoints = decodeUtf8(utf8);
    // A single scalar cannot contain an internal grapheme boundary.
    const auto graphemeBreaks = codePoints.size() > 1
        ? adapters::breakOpportunities(utf8, TextBoundaryKind::Grapheme)
        : std::vector<TextBoundaryStrength>();
    map.records.reserve(codePoints.size());
    size_t utf16Offset = 0;
    size_t graphemeIndex = 0;
    map.validUtf8 = true;
    for (size_t index = 0; index < codePoints.size(); ++index) {
        const auto& codePoint = codePoints[index];
        UnicodeScalarPositionRecord record;
        record.utf8Start = codePoint.offset;
        record.utf8End = codePoint.offset + codePoint.length;
        record.scalarStart = index;
        record.scalarEnd = index + 1;
        record.utf16Start = utf16Offset;
        record.utf16End = utf16Offset + utf16Width(codePoint.value);
        record.graphemeIndex = graphemeIndex;
        record.valid = codePoint.valid;
        map.validUtf8 = map.validUtf8 && codePoint.valid;
        map.records.push_back(record);
        utf16Offset = record.utf16End;
        // The break adapter reports per UTF-8 byte; use the scalar's final byte.
        const size_t breakIndex = codePoint.offset + std::max(size_t{1}, codePoint.length) - 1;
        if (index + 1 < codePoints.size() && breakIndex < graphemeBreaks.size() && graphemeBreaks[breakIndex] == TextBoundaryStrength::Allow) {
            ++graphemeIndex;
        }
    }
    map.scalarCount = map.records.size();
    map.utf16Units = utf16Offset;
    map.graphemeCount = map.records.empty() ? 0 : graphemeIndex + 1;
    return map;
}

}
