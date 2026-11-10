//
//  BidiResolver.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  BidiResolver.h
//  Markline
//

#ifndef BidiResolver_h
#define BidiResolver_h

#include "InteractionTypes.h"
#include "TextShaper.h"

#include <cstdint>
#include <string>
#include <vector>

namespace md {

// Unicode bidi levels are not binary: nested embeddings can produce level 2
// and above. Keep the complete resolved level and use its parity for direction.
using BidiLevel = uint8_t;

constexpr BidiLevel kBidiLevelLTR = 0;
constexpr BidiLevel kBidiLevelRTL = 1;

struct BidiRun {
    size_t textStart = 0;
    size_t textEnd = 0;
    SourceRange sourceRange;
    TextDirection direction = TextDirection::LeftToRight;
    BidiLevel level = kBidiLevelLTR;
};

struct BidiParagraph {
    std::vector<BidiRun> logicalRuns;
    std::vector<BidiRun> visualRuns;
    TextDirection baseDirection = TextDirection::LeftToRight;
};

BidiParagraph sliceBidiParagraph(const BidiParagraph& paragraph, size_t textStart, size_t textEnd, SourceRange sourceRange = SourceRange());

class BidiResolver {
public:
    virtual ~BidiResolver() = default;
    virtual BidiParagraph resolve(const std::string& text, SourceRange sourceRange = SourceRange()) const = 0;
};

class FallbackBidiResolver : public BidiResolver {
public:
    BidiParagraph resolve(const std::string& text, SourceRange sourceRange = SourceRange()) const override;
};

}

#endif
