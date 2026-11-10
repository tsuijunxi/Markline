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

#include <algorithm>

namespace md {
namespace {

size_t utf16Width(int32_t codePoint) {
    return codePoint > 0xffff ? 2 : 1;
}

const UnicodeScalarPositionRecord* recordForUtf8(const UnicodePositionMap& map, size_t offset) {
    for (const auto& record : map.records) {
        if (offset >= record.utf8Start && offset < record.utf8End) return &record;
    }
    return nullptr;
}

const UnicodeScalarPositionRecord* recordForUtf16(const UnicodePositionMap& map, size_t offset) {
    for (const auto& record : map.records) {
        if (offset >= record.utf16Start && offset < record.utf16End) return &record;
    }
    return nullptr;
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
    SourceRange range;
    for (const auto& record : records) {
        if (record.graphemeIndex != index) continue;
        if (!range.isValid()) range = {static_cast<int>(record.utf8Start), static_cast<int>(record.utf8End)};
        else range.end = static_cast<int>(record.utf8End);
    }
    return range;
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
    for (const auto& record : records) {
        if (record.utf8Start == static_cast<size_t>(range.start)) {
            output.scalarStart = record.scalarStart;
            output.graphemeStart = record.graphemeIndex;
        }
        if (record.utf8End == static_cast<size_t>(range.end)) {
            output.scalarEnd = record.scalarEnd;
            output.graphemeEnd = record.graphemeIndex + 1;
        }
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
    const std::vector<TextBoundary> graphemeBreaks = collectGraphemeBreaksUtf8(utf8);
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
        if (index + 1 < codePoints.size() && index < graphemeBreaks.size() && graphemeBreaks[index].strength == TextBoundaryStrength::Allow) {
            ++graphemeIndex;
        }
    }
    map.scalarCount = map.records.size();
    map.utf16Units = utf16Offset;
    map.graphemeCount = map.records.empty() ? 0 : graphemeIndex + 1;
    return map;
}

}
