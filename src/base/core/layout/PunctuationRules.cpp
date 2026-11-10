//
//  PunctuationRules.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  PunctuationRules.cpp
//  Markline
//

#include "PunctuationRules.h"

#include "UnicodeUtil.h"

#include <algorithm>
#include <vector>

namespace md {
namespace {

bool firstCodePoint(const std::string& text, int32_t& value) {
    std::vector<UnicodeCodePoint> codePoints = decodeUtf8(text);
    if (codePoints.empty()) return false;
    value = codePoints.front().value;
    return true;
}

bool lastCodePoint(const std::string& text, int32_t& value) {
    std::vector<UnicodeCodePoint> codePoints = decodeUtf8(text);
    if (codePoints.empty()) return false;
    value = codePoints.back().value;
    return true;
}

}

bool PunctuationRules::isLineStartProhibited(int32_t codePoint) {
    switch (codePoint) {
        case ',': case '.': case '!': case '?': case ':': case ';':
        case 0x3001: case 0x3002: case 0xFF0C: case 0xFF0E:
        case 0xFF01: case 0xFF1F: case 0xFF1B: case 0xFF1A:
        case 0x2019: case 0x201D: case 0x3009: case 0x300B:
        case 0x300D: case 0x300F: case 0x3011: case 0x3015:
        case 0x3017: case 0x3019: case 0xFF09: case 0xFF3D:
        case 0xFF5D: case 0x30FB:
            return true;
        default:
            return false;
    }
}

bool PunctuationRules::isLineEndProhibited(int32_t codePoint) {
    switch (codePoint) {
        case 0x2018: case 0x201C: case 0x3008: case 0x300A:
        case 0x300C: case 0x300E: case 0x3010: case 0x3014:
        case 0x3016: case 0x3018: case 0xFF08: case 0xFF3B:
        case 0xFF5B:
            return true;
        default:
            return false;
    }
}

bool PunctuationRules::isHanging(int32_t codePoint) {
    return codePoint == ',' || codePoint == '.' || codePoint == 0x3001 || codePoint == 0x3002 ||
           codePoint == 0xFF0C || codePoint == 0xFF0E || codePoint == 0xFF01 || codePoint == 0xFF1F ||
           codePoint == 0xFF1B || codePoint == 0xFF1A;
}

bool PunctuationRules::avoidsLineStart(const InlineItem& item) {
    if (item.type != InlineItemType::TextRun || item.text.empty()) return false;
    int32_t value = 0;
    return firstCodePoint(item.text, value) && isLineStartProhibited(value);
}

bool PunctuationRules::avoidsLineEnd(const InlineItem& item) {
    if (item.type != InlineItemType::TextRun || item.text.empty()) return false;
    int32_t value = 0;
    return lastCodePoint(item.text, value) && isLineEndProhibited(value);
}

HangingPunctuationAdjustment PunctuationRules::hangingAdjustment(const InlineItem& item, double measuredWidth) {
    HangingPunctuationAdjustment adjustment;
    if (item.type != InlineItemType::TextRun || item.text.empty() || measuredWidth <= 0.0) return adjustment;

    int32_t value = 0;
    if (!lastCodePoint(item.text, value) || !isHanging(value)) return adjustment;

    adjustment.applies = true;
    adjustment.amount = std::max(0.0, measuredWidth * 0.5);
    adjustment.role = PunctuationRuleRole::Hanging;
    return adjustment;
}

}
