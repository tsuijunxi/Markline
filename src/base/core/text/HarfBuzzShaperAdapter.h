//
//  HarfBuzzShaperAdapter.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "HarfBuzzFont.h"
#include "HarfBuzzShapingRequest.h"
#include "HarfBuzzVendor.h"

#include <string>

namespace md {

enum class HarfBuzzAdapterBackend {
    RealHarfBuzz,
    FallbackTextShaper
};

struct HarfBuzzAdapterOptions {
    HarfBuzzFontLifecycleOptions lifecycleOptions;
    std::string script;
    SourceRange sourceRange;
    uint64_t fontGeneration = 0;
    bool allowFallback = true;
};

struct HarfBuzzAdapterResult {
    HarfBuzzRetainedFont retainedFont;
    // Validation needs the source binding, not a copied shaping request.
    SourceRange requestedSourceRange;
    ShapedTextRun shapedRun;
    HarfBuzzAdapterBackend backend = HarfBuzzAdapterBackend::FallbackTextShaper;
    bool attemptedRealShaper = false;
    bool usedRealShaper = false;
    bool usedFallback = false;
    bool productionTransactionCommitted = false;
#if defined(DEBUG) && DEBUG
    std::string diagnostic;
#endif

    bool hasGlyphMapping() const;
};

class HarfBuzzShaperAdapter final {
public:
    static HarfBuzzAdapterResult shape(const std::string& text, const TextShaperOptions& shaperOptions, const HarfBuzzFontRequest& fontRequest,
        const HarfBuzzFontProvider& fontProvider, const HarfBuzzAdapterOptions& adapterOptions = HarfBuzzAdapterOptions());
};

}
