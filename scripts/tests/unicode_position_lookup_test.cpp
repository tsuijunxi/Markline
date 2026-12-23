//
//  unicode_position_lookup_test.cpp
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "UnicodePositionMap.h"

#include <algorithm>
#include <cassert>
#include <limits>
#include <tuple>
#include <vector>

namespace {
using namespace md;

// Independent reference for the previous linear implementation, including
// non-boundary affinities, empty ranges, invalid UTF-8 and out-of-range offsets.
size_t linearOffset(const UnicodePositionMap& map, size_t offset, bool fromUtf16,
                    TextOffsetAffinity affinity, bool* exact) {
    const size_t limit = fromUtf16 ? map.utf16Units : map.utf8Bytes;
    const size_t targetLimit = fromUtf16 ? map.utf8Bytes : map.utf16Units;
    *exact = offset <= limit;
    if (offset >= limit) return targetLimit;
    for (const auto& record : map.records) {
        const size_t start = fromUtf16 ? record.utf16Start : record.utf8Start;
        const size_t end = fromUtf16 ? record.utf16End : record.utf8End;
        if (offset < start || offset >= end) continue;
        *exact = offset == start;
        const bool leading = *exact || affinity == TextOffsetAffinity::Leading;
        return fromUtf16 ? (leading ? record.utf8Start : record.utf8End)
                         : (leading ? record.utf16Start : record.utf16End);
    }
    *exact = false;
    return targetLimit;
}

PlatformTextRange linearRange(const UnicodePositionMap& map, SourceRange range) {
    PlatformTextRange output;
    output.sourceBytes = range;
    if (!range.isValid() || static_cast<size_t>(range.end) > map.utf8Bytes) return output;
    bool startExact = false, endExact = false;
    output.iosUtf16Start = linearOffset(map, range.start, false, TextOffsetAffinity::Leading, &startExact);
    output.iosUtf16End = linearOffset(map, range.end, false, TextOffsetAffinity::Trailing, &endExact);
    output.androidUtf16Start = output.iosUtf16Start;
    output.androidUtf16End = output.iosUtf16End;
    for (const auto& record : map.records) {
        if (record.utf8Start == static_cast<size_t>(range.start)) {
            output.scalarStart = record.scalarStart; output.graphemeStart = record.graphemeIndex;
        }
        if (record.utf8End == static_cast<size_t>(range.end)) {
            output.scalarEnd = record.scalarEnd; output.graphemeEnd = record.graphemeIndex + 1;
        }
    }
    if (range.start == range.end && static_cast<size_t>(range.start) == map.utf8Bytes) {
        output.scalarStart = output.scalarEnd = map.scalarCount;
        output.graphemeStart = output.graphemeEnd = map.graphemeCount;
    }
    output.exact = startExact && endExact;
    return output;
}

auto values(const PlatformTextRange& r) {
    return std::make_tuple(r.sourceBytes.start, r.sourceBytes.end, r.iosUtf16Start, r.iosUtf16End,
        r.androidUtf16Start, r.androidUtf16End, r.scalarStart, r.scalarEnd,
        r.graphemeStart, r.graphemeEnd, r.exact);
}

void check(const std::string& text) {
    const auto map = UnicodePositionMap::build(text);
    const size_t maximum = std::max(map.utf8Bytes, map.utf16Units);
    std::vector<size_t> offsets;
    if (text.size() < 128) for (size_t i = 0; i <= maximum + 2; ++i) offsets.push_back(i);
    else offsets = {0, 1, 2, maximum / 2, maximum - 1, maximum, maximum + 1};
    offsets.push_back(std::numeric_limits<size_t>::max());
    for (size_t offset : offsets) for (bool fromUtf16 : {false, true}) {
        for (auto affinity : {TextOffsetAffinity::Leading, TextOffsetAffinity::Trailing}) {
            bool expectedExact = false, actualExact = false;
            const auto expected = linearOffset(map, offset, fromUtf16, affinity, &expectedExact);
            const auto actual = fromUtf16 ? map.utf8OffsetForUtf16(offset, affinity, &actualExact)
                                         : map.utf16OffsetForUtf8(offset, affinity, &actualExact);
            assert(actual == expected && actualExact == expectedExact);
        }
    }
    std::vector<int> endpoints{-1};
    for (size_t offset : offsets) if (offset <= maximum + 2) endpoints.push_back(static_cast<int>(offset));
    for (int start : endpoints) for (int end : endpoints) {
        const SourceRange range{start, end};
        assert(values(map.platformRangeForUtf8(range)) == values(linearRange(map, range)));
    }
    std::vector<size_t> graphemes{0, map.graphemeCount, map.graphemeCount + 1, std::numeric_limits<size_t>::max()};
    if (text.size() < 128) for (size_t i = 0; i < map.graphemeCount; ++i) graphemes.push_back(i);
    else graphemes.push_back(map.graphemeCount / 2);
    for (size_t index : graphemes) {
        SourceRange expected;
        for (const auto& record : map.records) if (record.graphemeIndex == index) {
            if (!expected.isValid()) expected = {static_cast<int>(record.utf8Start), static_cast<int>(record.utf8End)};
            else expected.end = static_cast<int>(record.utf8End);
        }
        const auto actual = map.utf8RangeForGrapheme(index);
        assert(actual.start == expected.start && actual.end == expected.end);
    }
}
} // namespace

void testUnicodePositionLookup() {
    for (const std::string text : {std::string(), std::string("ASCII\n\r\n"), std::string(u8"中文、العربية नमस्ते"),
         std::string(u8"😀👨‍👩‍👧‍👦👍🏽❤️🇨🇳1️⃣é"), std::string("A\0B", 3),
         std::string("\xff" "a\xc0\xaf"), std::string("\xf0\x9f\x98")}) check(text);
    std::string longText;
    for (int i = 0; i < 1024; ++i) longText.append(u8"A中文😀é👨‍👩‍👧‍👦");
    check(longText);
}
