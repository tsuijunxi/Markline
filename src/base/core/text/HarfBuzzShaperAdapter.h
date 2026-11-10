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
    HarfBuzzVendorInfo vendor;
    HarfBuzzFontHandle fontHandle;
    HarfBuzzShapingRequest request;
    ShapedTextRun shapedRun;
    HarfBuzzAdapterBackend backend = HarfBuzzAdapterBackend::FallbackTextShaper;
    bool attemptedRealShaper = false;
    bool usedRealShaper = false;
    bool usedFallback = false;
    bool productionTransactionCommitted = false;
    std::string diagnostic;

    bool hasGlyphMapping() const;
};

class HarfBuzzShaperAdapter final {
public:
    static const char* backendName(HarfBuzzAdapterBackend backend);
    static HarfBuzzAdapterResult shape(const std::string& text, const TextShaperOptions& shaperOptions, const HarfBuzzFontRequest& fontRequest,
        const HarfBuzzFontProvider& fontProvider, const HarfBuzzAdapterOptions& adapterOptions = HarfBuzzAdapterOptions());
};

}
