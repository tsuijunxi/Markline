//
//  AndroidOwnedFontShaper.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidOwnedFontShaper.h"
#include "DiagnosticConfig.h"

#include "HarfBuzzTextShaper.h"

#include <sstream>

namespace md {

bool AndroidOwnedFontShapeResult::ready() const {
    return usedSharedStorage && usedRealShaper && storage && !stableFontId.empty() && !shapedRun.glyphs.empty();
}

AndroidOwnedFontShapeResult AndroidOwnedFontShaper::shape(const AndroidOwnedFontBlob& font, const std::string& text, const TextShaperOptions& options,
    const std::string& script, SourceRange sourceRange) {
    AndroidOwnedFontShapeResult result;
    result.stableFontId = font.stableFontId;
    result.faceIndex = font.faceIndex;
    result.storage = font.storage;
    result.usedSharedStorage = font.storage && result.storage == font.storage;
    if (!font.ready()) {
        result.diagnostic = "Android owned font is not ready";
        return result;
    }
    if (text.empty()) {
        result.diagnostic = "text is empty";
        return result;
    }
    result.usedRealShaper = HarfBuzzTextShaper::available();
    if (font.shapingFont && font.shapingFont->blob.sharedData == font.storage && font.shapingFont->options.faceIndex == font.faceIndex) {
        result.shapedRun = HarfBuzzTextShaper::shapeFontFace(text, *font.shapingFont, options, script, sourceRange);
    } else {
        result.shapedRun = HarfBuzzTextShaper::shapeFontFace(text, font.storage->data(), font.storage->size(), font.faceIndex, options, script, sourceRange);
    }
    if (result.shapedRun.glyphs.empty()) result.diagnostic = "HarfBuzz produced no glyph mapping";
    else MARKLINE_DIAGNOSTIC(result.diagnostic = "shared Android font storage shaped");
    return result;
}

}
