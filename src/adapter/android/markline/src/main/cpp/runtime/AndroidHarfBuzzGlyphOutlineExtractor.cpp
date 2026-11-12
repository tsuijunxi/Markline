//
//  AndroidHarfBuzzGlyphOutlineExtractor.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidHarfBuzzGlyphOutlineExtractor.h"

#include "HarfBuzz.h"
#include <utility>

namespace md {
AndroidGlyphOutline AndroidHarfBuzzGlyphOutlineExtractor::extract(const AndroidOwnedFontBlob& font, uint32_t glyphId) {
    AndroidGlyphOutline result;
    result.glyphId = glyphId;
    result.fontWeight = font.request.weight;
    if (!font.ready()) {
        result.status = AndroidGlyphOutlineStatus::InvalidOutline;
        return result;
    }

    auto extracted = thirdparty::extractHarfBuzzGlyphOutline(font.storage->data(), font.storage->size(), font.faceIndex, glyphId);
    result.unitsPerEm = extracted.unitsPerEm;
    result.commands = std::move(extracted.commands);
    if (!thirdparty::harfBuzzAvailable() || !extracted.formatSupported) {
        result.status = AndroidGlyphOutlineStatus::UnsupportedOutlineFormat;
    } else if (!extracted.ready) {
        result.status = AndroidGlyphOutlineStatus::MissingGlyph;
    } else {
        result.status = AndroidGlyphOutlineStatus::Ready;
    }
    return result;
}

}
