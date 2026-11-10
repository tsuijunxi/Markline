//
//  CodeTextLayout.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CodeTextLayout.h"

#include <algorithm>

namespace md {
namespace {

size_t utf8SequenceLength(unsigned char byte) {
    if ((byte & 0x80) == 0) return 1;
    if ((byte & 0xE0) == 0xC0) return 2;
    if ((byte & 0xF0) == 0xE0) return 3;
    if ((byte & 0xF8) == 0xF0) return 4;
    return 1;
}

size_t displayWidth(const std::string& text, size_t offset, size_t length) {
    if (length == 1) return 1;
    unsigned int value = static_cast<unsigned char>(text[offset]) & (length == 2 ? 0x1F : length == 3 ? 0x0F : 0x07);
    for (size_t index = 1; index < length && offset + index < text.size(); ++index) {
        value = (value << 6) | (static_cast<unsigned char>(text[offset + index]) & 0x3F);
    }
    if ((value >= 0x1100 && value <= 0x115F) || (value >= 0x2E80 && value <= 0xA4CF) || (value >= 0xAC00 && value <= 0xD7A3) ||
        (value >= 0xF900 && value <= 0xFAFF) || (value >= 0x1F000 && value <= 0x1FAFF)) {
        return 2;
    }
    return 1;
}

}

std::string CodeTextLayout::expandTabs(const std::string& text, size_t initialDisplayColumn, size_t tabSize, size_t* finalDisplayColumn) {
    if (tabSize == 0) tabSize = 4;
    std::string expanded;
    expanded.reserve(text.size());
    size_t displayColumn = initialDisplayColumn;
    for (size_t offset = 0; offset < text.size();) {
        const size_t length = std::min(utf8SequenceLength(static_cast<unsigned char>(text[offset])), text.size() - offset);
        if (length == 1 && text[offset] == '\t') {
            const size_t spaces = tabSize - (displayColumn % tabSize);
            expanded.append(spaces, ' ');
            displayColumn += spaces;
        } else {
            expanded.append(text, offset, length);
            displayColumn += displayWidth(text, offset, length);
        }
        offset += length;
    }
    if (finalDisplayColumn) *finalDisplayColumn = displayColumn;
    return expanded;
}

}
