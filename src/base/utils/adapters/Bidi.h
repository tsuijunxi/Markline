//
//  Bidi.h
//  Markline
//
//  Created by tsuijunxi on 09/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace md { namespace adapters {

struct BidiResult {
    std::vector<int32_t> codePoints;
    std::vector<uint32_t> bidiTypes;
    std::vector<uint8_t> levels;
    std::vector<size_t> visualToLogical;
    std::vector<size_t> utf8Offsets;
    bool rightToLeft = false;
};

bool resolveBidi(const std::string& text, BidiResult& result);
bool reorderBidiLine(const std::string& text,
                     const BidiResult& paragraph,
                     size_t textStart,
                     size_t textEnd,
                     std::vector<size_t>& visualTextOffsets);
bool reorderBidiLine(const BidiResult& paragraph, size_t textStart, size_t textEnd, std::vector<size_t>& visualTextOffsets);

}}
