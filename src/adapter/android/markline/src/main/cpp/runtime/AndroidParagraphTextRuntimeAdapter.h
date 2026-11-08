#pragma once

#include "AndroidFontRunProvider.h"
#include "ParagraphLayoutTransaction.h"

namespace md {

class AndroidParagraphTextRuntimeAdapter final {
public:
    static FontFallbackRuntimeResult adapt(const AndroidFontRunProviderResult& input, const FontFallbackRuntimeOptions& options = FontFallbackRuntimeOptions());
};

}
