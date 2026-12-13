//
//  HarfBuzzShaperAdapter.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzzShaperAdapter.h"
#include <utility>


namespace md {

bool HarfBuzzAdapterResult::hasGlyphMapping() const {
    return !shapedRun.glyphs.empty() && !shapedRun.clusters.empty();
}

HarfBuzzAdapterResult HarfBuzzShaperAdapter::shape(const std::string& text, const TextShaperOptions& shaperOptions, const HarfBuzzFontRequest& fontRequest,
    const HarfBuzzFontProvider& fontProvider, const HarfBuzzAdapterOptions& adapterOptions) {
    HarfBuzzAdapterResult result;
    HarfBuzzFontBlob blob = fontProvider ? fontProvider(fontRequest) : HarfBuzzFontBlob();
    auto fontHandle = HarfBuzzFontHandle::prepare(fontRequest, std::move(blob), adapterOptions.lifecycleOptions);
    result.requestedSourceRange = adapterOptions.sourceRange;
    const auto& family = fontHandle.request.familyName.empty() ? shaperOptions.fontName : fontHandle.request.familyName;
    const bool requestReady = !text.empty() && !family.empty() && fontHandle.blob.isValid();

    result.attemptedRealShaper = fontHandle.valid() && requestReady;
    if (result.attemptedRealShaper) {
        TextShaperOptions resolvedOptions = shaperOptions;
        resolvedOptions.horizontalAdvances = fontHandle.blob.horizontalAdvances;
        // The handle carries instance axes/policy even without a cached face.
        result.shapedRun = HarfBuzzTextShaper::shapeFontFace(text, fontHandle,
            resolvedOptions, adapterOptions.script, adapterOptions.sourceRange);
        result.usedRealShaper = !result.shapedRun.empty();
    }

    if (!result.usedRealShaper && adapterOptions.allowFallback) {
        InlineItem item = InlineItem::textRun(text);
        item.sourceRange = adapterOptions.sourceRange;
        FallbackTextShaper fallback;
        result.shapedRun = fallback.shape(item, shaperOptions);
        result.usedFallback = true;
        result.backend = HarfBuzzAdapterBackend::FallbackTextShaper;
    } else if (result.usedRealShaper) {
        result.usedFallback = false;
        result.backend = HarfBuzzAdapterBackend::RealHarfBuzz;
    }

#if defined(DEBUG) && DEBUG
    if (result.usedRealShaper) {
        result.diagnostic = "real harfbuzz shaper used";
    } else if (result.usedFallback) {
        if (!fontHandle.valid()) {
            result.diagnostic = "font handle unavailable; fallback shaper used";
        } else if (!requestReady) {
            result.diagnostic = "shaping request incomplete; fallback shaper used";
        } else {
            result.diagnostic = "harfbuzz returned no glyphs; fallback shaper used";
        }
    } else {
        result.diagnostic = "harfbuzz unavailable and fallback disabled";
    }
#endif

    result.retainedFont = HarfBuzzRetainedFont::retain(std::move(fontHandle));
    return result;
}

}
