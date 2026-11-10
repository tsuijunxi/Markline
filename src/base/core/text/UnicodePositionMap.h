//
//  UnicodePositionMap.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "InteractionTypes.h"

#include <cstddef>
#include <string>
#include <vector>

namespace md {

enum class TextOffsetAffinity {
    Leading,
    Trailing
};

struct UnicodeScalarPositionRecord {
    size_t utf8Start = 0;
    size_t utf8End = 0;
    size_t scalarStart = 0;
    size_t scalarEnd = 0;
    size_t utf16Start = 0;
    size_t utf16End = 0;
    size_t graphemeIndex = 0;
    bool valid = false;
};

struct PlatformTextRange {
    SourceRange sourceBytes;
    size_t iosUtf16Start = 0;
    size_t iosUtf16End = 0;
    size_t androidUtf16Start = 0;
    size_t androidUtf16End = 0;
    size_t scalarStart = 0;
    size_t scalarEnd = 0;
    size_t graphemeStart = 0;
    size_t graphemeEnd = 0;
    bool exact = false;
};

struct UnicodePositionMap {
    std::vector<UnicodeScalarPositionRecord> records;
    size_t utf8Bytes = 0;
    size_t scalarCount = 0;
    size_t utf16Units = 0;
    size_t graphemeCount = 0;
    bool validUtf8 = false;

    static UnicodePositionMap build(const std::string& utf8);
    size_t utf8OffsetForUtf16(size_t offset, TextOffsetAffinity affinity, bool* exact = nullptr) const;
    size_t utf16OffsetForUtf8(size_t offset, TextOffsetAffinity affinity, bool* exact = nullptr) const;
    size_t utf8OffsetForScalar(size_t offset) const;
    SourceRange utf8RangeForGrapheme(size_t index) const;
    PlatformTextRange platformRangeForUtf8(SourceRange range) const;
    bool ready() const;
};

}
