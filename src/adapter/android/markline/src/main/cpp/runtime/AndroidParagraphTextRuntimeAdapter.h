//
//  AndroidParagraphTextRuntimeAdapter.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidFontRunProvider.h"
#include "FontFallbackRuntime.h"

namespace md {

class AndroidParagraphTextRuntimeAdapter final {
public:
    // Borrow input only during adaptation; the result owns its glyph/source data.
    // Consume provider temporaries; callers passing an lvalue retain their own copy.
    static FontFallbackRuntimeResult adapt(const InlineItem& item, AndroidFontRunProviderResult input, const FontFallbackRuntimeOptions& options = FontFallbackRuntimeOptions());
};

}
