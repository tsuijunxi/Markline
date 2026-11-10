//
//  FriBidiResolver.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FriBidiResolver.h"

#include "Bidi.h"

#include <algorithm>
#include <vector>


namespace md {
struct FriBidiResolver::PreparedParagraph::Analysis {
    thirdparty::BidiResult bidi;
};
namespace {

BidiParagraph resolveWithFriBidi(SourceRange sourceRange, const thirdparty::BidiResult& resolved) {
    BidiParagraph paragraph;
    paragraph.baseDirection = resolved.rightToLeft ? TextDirection::RightToLeft : TextDirection::LeftToRight;
    std::vector<size_t> logicalRunForCharacter(resolved.codePoints.size());
    for (size_t start = 0; start < resolved.codePoints.size();) {
        size_t end = start + 1;
        while (end < resolved.codePoints.size() && resolved.levels[end] == resolved.levels[start]) ++end;
        BidiRun run;
        run.textStart = resolved.utf8Offsets[start];
        run.textEnd = resolved.utf8Offsets[end];
        run.level = static_cast<BidiLevel>(resolved.levels[start]);
        run.direction = (resolved.levels[start] & 1) ? TextDirection::RightToLeft : TextDirection::LeftToRight;
        if (sourceRange.isValid()) run.sourceRange = {sourceRange.start + static_cast<int>(run.textStart), sourceRange.start + static_cast<int>(run.textEnd)};
        const size_t index = paragraph.logicalRuns.size();
        paragraph.logicalRuns.push_back(run);
        for (size_t i = start; i < end; ++i) logicalRunForCharacter[i] = index;
        start = end;
    }
    size_t previousRun = paragraph.logicalRuns.size();
    for (const size_t logicalCharacter : resolved.visualToLogical) {
        const size_t runIndex = logicalRunForCharacter[logicalCharacter];
        if (runIndex != previousRun) {
            paragraph.visualRuns.push_back(paragraph.logicalRuns[runIndex]);
            previousRun = runIndex;
        }
    }
    return paragraph;
}

}

bool FriBidiResolver::available() {
#ifdef MARKLINE_HAS_FRIBIDI
    return true;
#else
    return false;
#endif
}

BidiParagraph FriBidiResolver::resolve(const std::string& text, SourceRange sourceRange) const {
    return prepare(text, sourceRange).paragraph;
}

FriBidiResolver::PreparedParagraph FriBidiResolver::prepare(const std::string& text, SourceRange sourceRange) const {
    PreparedParagraph prepared;
    auto analysis = std::make_shared<PreparedParagraph::Analysis>();
    if (thirdparty::resolveBidi(text, analysis->bidi)) {
        prepared.paragraph = resolveWithFriBidi(sourceRange, analysis->bidi);
        prepared.analysis = std::move(analysis);
    } else {
        prepared.paragraph = FallbackBidiResolver().resolve(text, sourceRange);
    }
    return prepared;
}

bool FriBidiResolver::PreparedParagraph::reorderLine(size_t textStart, size_t textEnd, std::vector<size_t>& visualTextOffsets) const {
    if (!analysis) { visualTextOffsets.clear(); return false; }
    return thirdparty::reorderBidiLine(analysis->bidi, textStart, textEnd, visualTextOffsets);
}

bool FriBidiResolver::reorderLine(const std::string& paragraphText, size_t textStart, size_t textEnd, std::vector<size_t>& visualTextOffsets) const {
    return prepare(paragraphText).reorderLine(textStart, textEnd, visualTextOffsets);
}

}
