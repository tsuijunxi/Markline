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

int32_t codePointBeforeOffset(const std::string& text, size_t offset) {
    int32_t value = -1;
    for (const auto& codePoint : decodeUtf8(text)) {
        size_t end = codePoint.offset + (codePoint.length == 0 ? 1 : codePoint.length);
        if (end == offset) value = codePoint.value;
        if (end >= offset) break;
    }
    return value;
}

int32_t codePointAtOffset(const std::string& text, size_t offset) {
    for (const auto& codePoint : decodeUtf8(text)) {
        if (codePoint.offset == offset) return codePoint.value;
        if (codePoint.offset > offset) break;
    }
    return -1;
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

    std::vector<UnicodeCodePoint> codePoints = decodeUtf8(text);
    if (codePoints.empty()) return true;

    for (size_t i = 0; i + 1 < codePoints.size(); ++i) {
        const UnicodeCodePoint& left = codePoints[i];
        const UnicodeCodePoint& right = codePoints[i + 1];
        size_t boundary = left.offset + (left.length == 0 ? 1 : left.length);
        if (boundary != offset) continue;

        if (!isGraphemeBreak(left.value, right.value)) return false;
        if (left.value == 0x200D || right.value == 0x200D) return false;
        if (isIndicVirama(left.value) || isIndicVirama(right.value)) return false;
        if (isCombiningMark(right.value)) return false;
        return true;
    }

    return false;
}

std::vector<BreakOpportunity> LineBreakResolver::filterClusterUnsafe(const std::string& text, const std::vector<BreakOpportunity>& opportunities) {
    std::vector<BreakOpportunity> result;
    result.reserve(opportunities.size());
    for (const auto& opportunity : opportunities) {
        if (opportunity.strength == BreakStrength::Must || isClusterSafeOffset(text, opportunity.offset)) {
            result.push_back(opportunity);
        }
    }
    return result;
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

    result.opportunities = options.enforceClusterSafety ? collectClusterSafe(text, options.language) : collect(text, options.language);
    result.appliedClusterSafety = options.enforceClusterSafety;

    if (options.enableHyphenation) {
        for (size_t offset : hyphenationOffsets) {
            bool validOffset = offset > 0 && offset < text.size();
            bool clusterSafe = !options.enforceClusterSafety || isClusterSafeOffset(text, offset);
            if (validOffset && clusterSafe) {
                result.opportunities.push_back(makeOpportunity(offset, BreakStrength::Allow, BreakSource::Hyphenation, 20));
                result.appliedHyphenation = true;
            }
        }
    }

    if (options.enableCjkProhibition) {
        for (auto& opportunity : result.opportunities) {
            if (opportunity.strength == BreakStrength::Must) continue;
            int32_t before = codePointBeforeOffset(text, opportunity.offset);
            int32_t after = codePointAtOffset(text, opportunity.offset);
            if (PunctuationRules::isLineEndProhibited(before) || PunctuationRules::isLineStartProhibited(after)) {
                opportunity.strength = BreakStrength::Avoid;
                opportunity.penalty = std::max(opportunity.penalty, 1000);
                result.appliedCjkProhibition = true;
            }
        }
    }

    if (options.enableHangingPunctuation) {
        for (auto& opportunity : result.opportunities) {
            int32_t before = codePointBeforeOffset(text, opportunity.offset);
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
