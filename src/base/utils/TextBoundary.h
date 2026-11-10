//
//  TextBoundary.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  TextBoundary.h
//  Markline
//

#ifndef TextBoundary_h
#define TextBoundary_h

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace md {

enum class TextBoundaryKind {
    Line,
    Word,
    Grapheme
};

enum class TextBoundaryStrength {
    None,
    Allow,
    Must,
    InsideCharacter,
    Indeterminate
};

struct TextBoundary {
    size_t offset = 0;
    size_t length = 0;
    int32_t codePoint = 0;
    TextBoundaryKind kind = TextBoundaryKind::Line;
    TextBoundaryStrength strength = TextBoundaryStrength::None;
};

std::vector<TextBoundary> collectLineBreaksUtf8(const std::string& text, const char* lang = nullptr);
std::vector<TextBoundary> collectWordBreaksUtf8(const std::string& text, const char* lang = nullptr);
std::vector<TextBoundary> collectGraphemeBreaksUtf8(const std::string& text, const char* lang = nullptr);

}

#endif
