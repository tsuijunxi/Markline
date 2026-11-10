//
//  BidiResolver.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  BidiResolver.cpp
//  Markline
//

#include "BidiResolver.h"

#include "UnicodeUtil.h"

#include <algorithm>

namespace md {
namespace {

bool isRtlCodePoint(int32_t codePoint) {
    return (codePoint >= 0x0590 && codePoint <= 0x08FF) || (codePoint >= 0xFB1D && codePoint <= 0xFDFF) || (codePoint >= 0xFE70 && codePoint <= 0xFEFF);
}

TextDirection directionForCodePoint(int32_t codePoint) {
    return isRtlCodePoint(codePoint) ? TextDirection::RightToLeft : TextDirection::LeftToRight;
}

BidiLevel levelForDirection(TextDirection direction) {
    return direction == TextDirection::RightToLeft ? kBidiLevelRTL : kBidiLevelLTR;
}

BidiRun sliceRun(const BidiRun& run, size_t textStart, size_t textEnd, SourceRange sourceRange) {
    BidiRun sliced = run;
    const size_t intersectionStart = std::max(run.textStart, textStart);
    const size_t intersectionEnd = std::min(run.textEnd, textEnd);
    sliced.textStart = intersectionStart - textStart;
    sliced.textEnd = intersectionEnd - textStart;
    if (sourceRange.isValid()) {
        sliced.sourceRange = {sourceRange.start + static_cast<int>(sliced.textStart), sourceRange.start + static_cast<int>(sliced.textEnd)};
    } else {
        sliced.sourceRange = SourceRange();
    }
    return sliced;
}

}

BidiParagraph sliceBidiParagraph(const BidiParagraph& paragraph, size_t textStart, size_t textEnd, SourceRange sourceRange) {
    BidiParagraph sliced;
    sliced.baseDirection = paragraph.baseDirection;
    if (textStart >= textEnd) return sliced;
    for (const BidiRun& run : paragraph.logicalRuns) {
        if (run.textEnd <= textStart || run.textStart >= textEnd) continue;
        sliced.logicalRuns.push_back(sliceRun(run, textStart, textEnd, sourceRange));
    }
    for (const BidiRun& run : paragraph.visualRuns) {
        if (run.textEnd <= textStart || run.textStart >= textEnd) continue;
        sliced.visualRuns.push_back(sliceRun(run, textStart, textEnd, sourceRange));
    }
    return sliced;
}

BidiParagraph FallbackBidiResolver::resolve(const std::string& text, SourceRange sourceRange) const {
    BidiParagraph paragraph;
    std::vector<UnicodeCodePoint> codePoints = decodeUtf8(text);
    if (codePoints.empty()) return paragraph;

    paragraph.baseDirection = TextDirection::LeftToRight;
    for (const auto& codePoint : codePoints) {
        if (directionForCodePoint(codePoint.value) == TextDirection::RightToLeft) {
            paragraph.baseDirection = TextDirection::RightToLeft;
            break;
        }
    }

    BidiRun current;
    bool hasRun = false;
    for (const auto& codePoint : codePoints) {
        TextDirection direction = directionForCodePoint(codePoint.value);
        size_t byteLength = codePoint.length == 0 ? 1 : codePoint.length;
        size_t textEnd = codePoint.offset + byteLength;

        if (!hasRun || current.direction != direction) {
            if (hasRun) paragraph.logicalRuns.push_back(current);
            current = BidiRun();
            current.textStart = codePoint.offset;
            current.direction = direction;
            current.level = levelForDirection(direction);
            hasRun = true;
        }

        current.textEnd = textEnd;
        if (sourceRange.isValid()) {
            current.sourceRange.start = sourceRange.start + static_cast<int>(current.textStart);
            current.sourceRange.end = sourceRange.start + static_cast<int>(current.textEnd);
        }
    }

    if (hasRun) paragraph.logicalRuns.push_back(current);

    paragraph.visualRuns = paragraph.logicalRuns;
    if (paragraph.baseDirection == TextDirection::RightToLeft) {
        std::reverse(paragraph.visualRuns.begin(), paragraph.visualRuns.end());
    }
    return paragraph;
}

}
