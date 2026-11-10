//
//  TextBoundary.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  TextBoundary.cpp
//  Markline
//

#include "TextBoundary.h"

#include "UnicodeUtil.h"
#include "LineBreak.h"

namespace md {
namespace {

std::vector<TextBoundary> collectUtf8Boundaries(const std::string& text, TextBoundaryKind kind, const std::vector<TextBoundaryStrength>& rawBreaks) {
    std::vector<TextBoundary> boundaries;
    if (text.empty()) return boundaries;

    std::vector<UnicodeCodePoint> codePoints = decodeUtf8(text);
    boundaries.reserve(codePoints.size());

    for (const auto& codePoint : codePoints) {
        size_t length = codePoint.length == 0 ? 1 : codePoint.length;
        size_t breakIndex = codePoint.offset + length - 1;
        TextBoundary boundary;
        boundary.offset = codePoint.offset + length;
        boundary.length = length;
        boundary.codePoint = codePoint.value;
        boundary.kind = kind;
        boundary.strength = breakIndex < rawBreaks.size() ? rawBreaks[breakIndex] : TextBoundaryStrength::None;
        boundaries.push_back(boundary);
    }

    return boundaries;
}

}

std::vector<TextBoundary> collectLineBreaksUtf8(const std::string& text, const char* lang) {
    if (text.empty()) return {};
    const auto raw = thirdparty::breakOpportunities(text, TextBoundaryKind::Line, lang);
    return collectUtf8Boundaries(text, TextBoundaryKind::Line, raw);
}

std::vector<TextBoundary> collectWordBreaksUtf8(const std::string& text, const char* lang) {
    if (text.empty()) return {};
    const auto raw = thirdparty::breakOpportunities(text, TextBoundaryKind::Word, lang);
    return collectUtf8Boundaries(text, TextBoundaryKind::Word, raw);
}

std::vector<TextBoundary> collectGraphemeBreaksUtf8(const std::string& text, const char* lang) {
    if (text.empty()) return {};
    const auto raw = thirdparty::breakOpportunities(text, TextBoundaryKind::Grapheme, lang);
    return collectUtf8Boundaries(text, TextBoundaryKind::Grapheme, raw);
}

}
