//
//  AndroidFontStyleSynthesis.h
//  Markline
//
//  Created by tsuijunxi on 11/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "Font.h"

namespace md {

// In-place synthesis changes ink, never the shaped glyph IDs or advances.
inline float androidSyntheticBoldStrokeWidth(int fontSize, int requestedStyle, int physicalWeight, bool colorGlyphs) {
    if (fontSize <= 0 || !(requestedStyle & Font::BOLD) || physicalWeight < 1 || physicalWeight >= 600 || colorGlyphs) return 0;
    return static_cast<float>(fontSize) / 24;
}

}
