//
//  AndroidHarfBuzzGlyphOutlineExtractor.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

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
