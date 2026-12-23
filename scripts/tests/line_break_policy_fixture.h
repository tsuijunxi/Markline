//
//  line_break_policy_fixture.h
//  Markline
//
//  Created by tsuijunxi on 12/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

// Experimental policy composition used only by boundary regression tests.
// Production layout uses LineBreakResolver::collectClusterSafe directly.
#include "BreakOpportunity.h"
#include "UnicodeUtil.h"

#include <algorithm>
#include <iterator>
#include <vector>

namespace line_break_test {
using md::BreakOpportunity;
using md::BreakSource;
using md::BreakStrength;
using md::UnicodeCodePoint;
using md::decodeUtf8;

struct Options {
    bool enforceClusterSafety = true;
    bool enableHyphenation = false;
    bool enableCjkProhibition = false;
    bool enableHangingPunctuation = false;
    bool codeSpanNoWrap = false;
    const char* language = nullptr;
};

struct Result {
    std::vector<BreakOpportunity> opportunities;
    bool appliedClusterSafety = false;
    bool appliedHyphenation = false;
    bool appliedCjkProhibition = false;
    bool appliedHangingPunctuation = false;
    bool appliedCodeSpanNoWrap = false;
};

inline BreakOpportunity makeOpportunity(size_t offset, BreakStrength strength, BreakSource source, int penalty) {
    BreakOpportunity opportunity;
    opportunity.offset = offset;
    opportunity.strength = strength;
    opportunity.source = source;
    opportunity.penalty = penalty;
    return opportunity;
}

inline auto codePointAtOrAfter(const std::vector<UnicodeCodePoint>& codePoints, size_t offset)
    -> std::vector<UnicodeCodePoint>::const_iterator {
    return std::lower_bound(codePoints.begin(), codePoints.end(), offset,
        [](const UnicodeCodePoint& point, size_t value) { return point.offset < value; });
}

inline int32_t codePointBeforeOffset(const std::vector<UnicodeCodePoint>& codePoints, size_t offset) {
    auto right = codePointAtOrAfter(codePoints, offset);
    if (right == codePoints.begin()) return -1;
    const auto& left = *std::prev(right);
    return left.offset + (left.length == 0 ? 1 : left.length) == offset ? left.value : -1;
}

inline int32_t codePointAtOffset(const std::vector<UnicodeCodePoint>& codePoints, size_t offset) {
    const auto point = codePointAtOrAfter(codePoints, offset);
    return point != codePoints.end() && point->offset == offset ? point->value : -1;
}

inline void sortAndUnique(std::vector<BreakOpportunity>& opportunities) {
    std::sort(opportunities.begin(), opportunities.end(), [](const BreakOpportunity& left, const BreakOpportunity& right) {
        if (left.offset != right.offset) return left.offset < right.offset;
        return static_cast<int>(left.source) < static_cast<int>(right.source);
    });
    opportunities.erase(std::unique(opportunities.begin(), opportunities.end(), [](const BreakOpportunity& left, const BreakOpportunity& right) {
        return left.offset == right.offset && left.source == right.source;
    }), opportunities.end());
}

inline bool isLineStartProhibited(int32_t codePoint) {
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

inline bool isLineEndProhibited(int32_t codePoint) {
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

inline bool isHanging(int32_t codePoint) {
    return codePoint == ',' || codePoint == '.' || codePoint == 0x3001 || codePoint == 0x3002 ||
           codePoint == 0xFF0C || codePoint == 0xFF0E || codePoint == 0xFF01 || codePoint == 0xFF1F ||
           codePoint == 0xFF1B || codePoint == 0xFF1A;
}

inline Result resolvePolicy(const std::string& text, const Options& options,
    const std::vector<size_t>& hyphenationOffsets = {}) {
    Result result;
    if (text.empty()) return result;

    if (options.codeSpanNoWrap) {
        result.opportunities.push_back(makeOpportunity(text.size(), BreakStrength::Must, BreakSource::Manual, -10000));
        result.appliedCodeSpanNoWrap = true;
        return result;
    }

    const auto codePoints = options.enforceClusterSafety || options.enableCjkProhibition || options.enableHangingPunctuation
        ? decodeUtf8(text) : std::vector<UnicodeCodePoint>();
    result.opportunities = md::LineBreakResolver::collect(text, options.language);
    if (options.enforceClusterSafety) {
        result.opportunities = md::LineBreakResolver::filterClusterUnsafe(text, result.opportunities);
    }
    result.appliedClusterSafety = options.enforceClusterSafety;

    if (options.enableHyphenation) {
        for (size_t offset : hyphenationOffsets) {
            bool validOffset = offset > 0 && offset < text.size();
            bool clusterSafe = !options.enforceClusterSafety || md::LineBreakResolver::isClusterSafeOffset(text, offset);
            if (validOffset && clusterSafe) {
                result.opportunities.push_back(makeOpportunity(offset, BreakStrength::Allow, BreakSource::Hyphenation, 20));
                result.appliedHyphenation = true;
            }
        }
    }

    if (options.enableCjkProhibition) {
        for (auto& opportunity : result.opportunities) {
            if (opportunity.strength == BreakStrength::Must) continue;
            int32_t before = codePointBeforeOffset(codePoints, opportunity.offset);
            int32_t after = codePointAtOffset(codePoints, opportunity.offset);
            if (isLineEndProhibited(before) || isLineStartProhibited(after)) {
                opportunity.strength = BreakStrength::Avoid;
                opportunity.penalty = std::max(opportunity.penalty, 1000);
                result.appliedCjkProhibition = true;
            }
        }
    }

    if (options.enableHangingPunctuation) {
        for (auto& opportunity : result.opportunities) {
            int32_t before = codePointBeforeOffset(codePoints, opportunity.offset);
            if (isHanging(before)) {
                opportunity.penalty = std::min(opportunity.penalty, -10);
                result.appliedHangingPunctuation = true;
            }
        }
    }

    sortAndUnique(result.opportunities);
    return result;
}

} // namespace line_break_test
