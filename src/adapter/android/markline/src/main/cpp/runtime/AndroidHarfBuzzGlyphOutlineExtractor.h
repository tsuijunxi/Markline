#pragma once

#include "AndroidAssetFontProviderRuntime.h"
#include "AndroidGlyphOutlinePathBackend.h"

#include <cstdint>

namespace md {

class AndroidHarfBuzzGlyphOutlineExtractor final {
public:
    static AndroidGlyphOutline extract(const AndroidOwnedFontBlob& font, uint32_t glyphId);
};

}
