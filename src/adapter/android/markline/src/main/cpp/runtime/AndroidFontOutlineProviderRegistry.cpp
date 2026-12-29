//
//  AndroidFontOutlineProviderRegistry.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidFontOutlineProviderRegistry.h"

#include "AndroidHarfBuzzGlyphOutlineExtractor.h"

#include <utility>

namespace md {

AndroidFontOutlineProviderRegistry::AndroidFontOutlineProviderRegistry(AndroidFontCatalogSnapshot snapshot, AndroidOwnedFontOutlineExtractor extractor)
    : snapshot_(std::move(snapshot)), extractor_(std::move(extractor)) {
    if (!extractor_) {
        extractor_ = [](const AndroidOwnedFontBlob& font, uint32_t glyphId) {
            return AndroidHarfBuzzGlyphOutlineExtractor::extract(font, glyphId);
        };
    }
}

bool AndroidFontOutlineProviderRegistry::ready() const {
    return snapshot_.ready() && snapshot_.ownedFonts && !snapshot_.ownedFonts->empty() && extractor_;
}

uint64_t AndroidFontOutlineProviderRegistry::generation() const { return snapshot_.generation; }

size_t AndroidFontOutlineProviderRegistry::fontCount() const {
    return snapshot_.ownedFonts ? snapshot_.ownedFonts->size() : 0;
}

AndroidGlyphOutlineProvider AndroidFontOutlineProviderRegistry::provider() const {
    const AndroidFontCatalogSnapshot retained = snapshot_;
    const AndroidOwnedFontOutlineExtractor extractor = extractor_;
    return [retained, extractor](const std::string& stableFontId, uint64_t requestedGeneration, uint32_t glyphId) {
        AndroidGlyphOutline rejected;
        rejected.glyphId = glyphId;
        if (!retained.ownedFonts || requestedGeneration != retained.generation) {
            rejected.status = AndroidGlyphOutlineStatus::InvalidOutline;
            return rejected;
        }
        const auto found = retained.ownedFonts->find(stableFontId);
        if (found == retained.ownedFonts->end()) {
            rejected.status = AndroidGlyphOutlineStatus::FontUnavailable;
            return rejected;
        }
        const auto& font = found->second.materialized();
        if (!font.ready()) {
            rejected.status = AndroidGlyphOutlineStatus::FontUnavailable;
            return rejected;
        }
        return extractor(font, glyphId);
    };
}

}
