//
//  HarfBuzzShapingRequest.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "HarfBuzzFont.h"

#include <string>
#include <vector>

namespace md {

struct HarfBuzzShapingRequest {
    std::string text;
    SourceRange sourceRange;
    std::string familyName;
    int fontStyle = 0;
    int fontSize = 10;
    std::string language;
    std::string script;
    TextDirection direction = TextDirection::LeftToRight;
    unsigned int faceIndex = 0;
    int xScale = 0;
    int yScale = 0;
    std::string fontBlobFingerprint;
    std::vector<OpenTypeFeature> features;
#if defined(DEBUG) && DEBUG
    // Diagnostic serialization only; never used as a shaping/cache identity.
    std::string stableKey;
    std::string diagnostic;
#endif

    bool canShape() const;
    static HarfBuzzShapingRequest build(const std::string& text, const TextShaperOptions& options, const HarfBuzzFontHandle& fontHandle,
        const std::string& script = std::string(), SourceRange sourceRange = SourceRange());
    static std::string computeFontBlobFingerprint(const HarfBuzzFontBlob& blob);
};

}
