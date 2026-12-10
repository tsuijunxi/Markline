//
//  AndroidParagraphTextRuntimeAdapter.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidFontRunProvider.h"
#include "ParagraphLayoutTransaction.h"

namespace md {

class AndroidParagraphTextRuntimeAdapter final {
public:
    // Consume provider temporaries; callers passing an lvalue retain their own copy.
    static FontFallbackRuntimeResult adapt(AndroidFontRunProviderResult input, const FontFallbackRuntimeOptions& options = FontFallbackRuntimeOptions());
};

}
