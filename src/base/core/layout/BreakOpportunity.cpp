//
//  BreakOpportunity.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  BreakOpportunity.cpp
//  Markline
//

#include "BreakOpportunity.h"

#include "PunctuationRules.h"
#include "TextBoundary.h"
#include "UnicodeUtil.h"

#include <algorithm>
#include <iterator>

namespace md {
namespace {

BreakOpportunity makeOpportunity(size_t offset, BreakStrength strength, BreakSource source, int penalty) {
    BreakOpportunity opportunity;
    opportunity.offset = offset;
    opportunity.strength = strength;
    opportunity.source = source;
    opportunity.penalty = penalty;
    return opportunity;
}

BreakStrength mapBoundaryStrength(TextBoundaryStrength strength) {
    switch (strength) {
        case TextBoundaryStrength::Must:
            return BreakStrength::Must;
        case TextBoundaryStrength::Allow:
            return BreakStrength::Allow;
        case TextBoundaryStrength::None:
        case TextBoundaryStrength::InsideCharacter:
        case TextBoundaryStrength::Indeterminate:
        default:
            return BreakStrength::None;
    }
}

bool isIndicVirama(int32_t codePoint) {
    return codePoint == 0x094D || codePoint == 0x09CD || codePoint == 0x0A4D || codePoint == 0x0ACD || codePoint == 0x0B4D || codePoint == 0x0BCD ||
           codePoint == 0x0C4D || codePoint == 0x0CCD || codePoint == 0x0D4D;
}

bool isCombiningMark(int32_t codePoint) {
    return (codePoint >= 0x0300 && codePoint <= 0x036F) || (codePoint >= 0x1AB0 && codePoint <= 0x1AFF) || (codePoint >= 0x1DC0 && codePoint <= 0x1DFF) ||
           (codePoint >= 0x20D0 && codePoint <= 0x20FF) || (codePoint >= 0xFE20 && codePoint <= 0xFE2F);
}

auto codePointAtOrAfter(const std::vector<UnicodeCodePoint>& codePoints, size_t offset)
    -> std::vector<UnicodeCodePoint>::const_iterator {
    return std::lower_bound(codePoints.begin(), codePoints.end(), offset,
        [](const UnicodeCodePoint& point, size_t value) { return point.offset < value; });
}

int32_t codePointBeforeOffset(const std::vector<UnicodeCodePoint>& codePoints, size_t offset) {
    auto right = codePointAtOrAfter(codePoints, offset);
    if (right == codePoints.begin()) return -1;
    const auto& left = *std::prev(right);
    return left.offset + (left.length == 0 ? 1 : left.length) == offset ? left.value : -1;
}

int32_t codePointAtOffset(const std::vector<UnicodeCodePoint>& codePoints, size_t offset) {
    const auto point = codePointAtOrAfter(codePoints, offset);
    return point != codePoints.end() && point->offset == offset ? point->value : -1;
}

bool clusterSafeOffset(const std::vector<UnicodeCodePoint>& codePoints, size_t textSize, size_t offset) {
    if (offset == 0 || offset >= textSize || codePoints.empty()) return true;
    const auto right = codePointAtOrAfter(codePoints, offset);
    if (right == codePoints.begin() || right == codePoints.end() || right->offset != offset) return false;
    const auto& left = *std::prev(right);
    if (left.offset + (left.length == 0 ? 1 : left.length) != offset) return false;
    return isGraphemeBreak(left.value, right->value) && left.value != 0x200D && right->value != 0x200D &&
        !isIndicVirama(left.value) && !isIndicVirama(right->value) && !isCombiningMark(right->value);
}

std::vector<BreakOpportunity> filterClusterUnsafeDecoded(const std::vector<UnicodeCodePoint>& codePoints, size_t textSize,
    const std::vector<BreakOpportunity>& opportunities) {
    std::vector<BreakOpportunity> result;
    result.reserve(opportunities.size());
    // Unicode break candidates are ordered. Keep a cursor for this common path;
    // callers with arbitrary offsets retain the exact binary-search behavior.
    auto right = codePoints.begin();
    size_t previousOffset = 0;
    for (const auto& opportunity : opportunities) {
        const size_t offset = opportunity.offset;
        bool safe = opportunity.strength == BreakStrength::Must || offset == 0 || offset >= textSize || codePoints.empty();
        if (!safe) {
            if (offset < previousOffset) right = codePointAtOrAfter(codePoints, offset);
            else while (right != codePoints.end() && right->offset < offset) ++right;
            if (right != codePoints.begin() && right != codePoints.end() && right->offset == offset) {
                const auto& left = *std::prev(right);
                safe = left.offset + (left.length == 0 ? 1 : left.length) == offset &&
                    isGraphemeBreak(left.value, right->value) && left.value != 0x200D && right->value != 0x200D &&
                    !isIndicVirama(left.value) && !isIndicVirama(right->value) && !isCombiningMark(right->value);
            }
            previousOffset = offset;
        }
        if (safe) result.push_back(opportunity);
    }
    return result;
}

void sortAndUnique(std::vector<BreakOpportunity>& opportunities) {
    std::sort(opportunities.begin(), opportunities.end(), [](const BreakOpportunity& left, const BreakOpportunity& right) {
        if (left.offset != right.offset) return left.offset < right.offset;
        return static_cast<int>(left.source) < static_cast<int>(right.source);
    });
    opportunities.erase(std::unique(opportunities.begin(), opportunities.end(), [](const BreakOpportunity& left, const BreakOpportunity& right) {
        return left.offset == right.offset && left.source == right.source;
    }), opportunities.end());
}

}

bool LineBreakResolver::isClusterSafeOffset(const std::string& text, size_t offset) {
    if (offset == 0 || offset >= text.size()) return true;
    return clusterSafeOffset(decodeUtf8(text), text.size(), offset);
}

std::vector<BreakOpportunity> LineBreakResolver::filterClusterUnsafe(const std::string& text, const std::vector<BreakOpportunity>& opportunities) {
    // Decode once for the entire batch; each candidate then needs only a binary lookup.
    return filterClusterUnsafeDecoded(decodeUtf8(text), text.size(), opportunities);
}

std::vector<BreakOpportunity> LineBreakResolver::collect(const std::string& text, const char* lang) {
    std::vector<BreakOpportunity> opportunities;
    if (text.empty()) return opportunities;
    for (const auto& boundary : collectLineBreaksUtf8(text, lang)) {
        BreakStrength strength = mapBoundaryStrength(boundary.strength);
        if (strength == BreakStrength::None) continue;
        opportunities.push_back(makeOpportunity(boundary.offset, strength, BreakSource::UnicodeLineBreak, 0));
    }
    // The paragraph end is always a valid terminal break.
    opportunities.push_back(makeOpportunity(text.size(), BreakStrength::Allow, BreakSource::UnicodeLineBreak, 0));
    sortAndUnique(opportunities);
    return opportunities;
}

std::vector<BreakOpportunity> LineBreakResolver::collectClusterSafe(const std::string& text, const char* lang) {
    return filterClusterUnsafe(text, collect(text, lang));
}

std::vector<BreakOpportunity> LineBreakResolver::collectGraphemeBoundaries(const std::string& text, const char* lang) {
    std::vector<BreakOpportunity> opportunities;
    for (const auto& boundary : collectGraphemeBreaksUtf8(text, lang)) {
        BreakStrength strength = mapBoundaryStrength(boundary.strength);
        if (strength == BreakStrength::None) continue;
        opportunities.push_back(makeOpportunity(boundary.offset, strength, BreakSource::UnicodeGraphemeBreak, 0));
    }
    return opportunities;
}

LineBreakingPolicyResult LineBreakResolver::resolvePolicy(const std::string& text, const LineBreakingPolicyOptions& options,
    const std::vector<size_t>& hyphenationOffsets) {
    LineBreakingPolicyResult result;
    if (text.empty()) return result;

    if (options.codeSpanNoWrap) {
        result.opportunities.push_back(makeOpportunity(text.size(), BreakStrength::Must, BreakSource::Manual, -10000));
        result.appliedCodeSpanNoWrap = true;
        return result;
    }

    const auto codePoints = options.enforceClusterSafety || options.enableCjkProhibition || options.enableHangingPunctuation
        ? decodeUtf8(text) : std::vector<UnicodeCodePoint>();
    result.opportunities = collect(text, options.language);
    if (options.enforceClusterSafety) {
        result.opportunities = filterClusterUnsafeDecoded(codePoints, text.size(), result.opportunities);
    }
    result.appliedClusterSafety = options.enforceClusterSafety;

    if (options.enableHyphenation) {
        for (size_t offset : hyphenationOffsets) {
            bool validOffset = offset > 0 && offset < text.size();
            bool clusterSafe = !options.enforceClusterSafety || clusterSafeOffset(codePoints, text.size(), offset);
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
            if (PunctuationRules::isLineEndProhibited(before) || PunctuationRules::isLineStartProhibited(after)) {
                opportunity.strength = BreakStrength::Avoid;
                opportunity.penalty = std::max(opportunity.penalty, 1000);
                result.appliedCjkProhibition = true;
            }
        }
    }

    if (options.enableHangingPunctuation) {
        for (auto& opportunity : result.opportunities) {
            int32_t before = codePointBeforeOffset(codePoints, opportunity.offset);
            if (PunctuationRules::isHanging(before)) {
                opportunity.penalty = std::min(opportunity.penalty, -10);
                result.appliedHangingPunctuation = true;
            }
        }
    }

    sortAndUnique(result.opportunities);
    return result;
}

}
