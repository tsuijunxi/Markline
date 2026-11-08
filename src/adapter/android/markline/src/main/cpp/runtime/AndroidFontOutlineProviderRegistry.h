#pragma once

#include "AndroidFontCatalogRegistry.h"
#include "AndroidGlyphOutlinePathBackend.h"

#include <functional>

namespace md {

using AndroidOwnedFontOutlineExtractor = std::function<AndroidGlyphOutline(const AndroidOwnedFontBlob& font, uint32_t glyphId)>;

class AndroidFontOutlineProviderRegistry {
public:
    explicit AndroidFontOutlineProviderRegistry(AndroidFontCatalogSnapshot snapshot,
        AndroidOwnedFontOutlineExtractor extractor = AndroidOwnedFontOutlineExtractor());

    bool ready() const;
    uint64_t generation() const;
    size_t fontCount() const;
    AndroidGlyphOutlineProvider provider() const;

private:
    AndroidFontCatalogSnapshot snapshot_;
    AndroidOwnedFontOutlineExtractor extractor_;
};

}
