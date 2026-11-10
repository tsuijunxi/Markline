//
//  HarfBuzzShaperAdapter.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzzShaperAdapter.h"

#include <sstream>

namespace md {

bool HarfBuzzAdapterResult::hasGlyphMapping() const {
    return !shapedRun.glyphs.empty() && !shapedRun.clusters.empty();
}

const char* HarfBuzzShaperAdapter::backendName(HarfBuzzAdapterBackend backend) {
    switch (backend) {
        case HarfBuzzAdapterBackend::RealHarfBuzz: return "real-harfbuzz";
        case HarfBuzzAdapterBackend::FallbackTextShaper: return "fallback-text-shaper";
    }
    return "fallback-text-shaper";
}

HarfBuzzAdapterResult HarfBuzzShaperAdapter::shape(const std::string& text, const TextShaperOptions& shaperOptions, const HarfBuzzFontRequest& fontRequest,
    const HarfBuzzFontProvider& fontProvider, const HarfBuzzAdapterOptions& adapterOptions) {
    HarfBuzzAdapterResult result;
    result.vendor = HarfBuzzVendor::info();
    HarfBuzzFontBlob blob = fontProvider ? fontProvider(fontRequest) : HarfBuzzFontBlob();
    result.fontHandle = HarfBuzzFontHandle::prepare(fontRequest, blob, adapterOptions.lifecycleOptions);
    result.request = HarfBuzzShapingRequest::build(text, shaperOptions, result.fontHandle, adapterOptions.script, adapterOptions.sourceRange);

    result.attemptedRealShaper = result.vendor.enabled && result.fontHandle.valid() && result.request.canShape();
    if (result.attemptedRealShaper) {
        TextShaperOptions resolvedOptions = shaperOptions;
        resolvedOptions.horizontalAdvances = blob.horizontalAdvances;
        if (adapterOptions.fontGeneration > 0 && !result.fontHandle.cacheKey.empty()) {
            result.shapedRun = HarfBuzzTextShaper::shapeCachedFontFace(text, result.fontHandle.blob.bytes(), result.fontHandle.blob.byteSize(),
                result.fontHandle.options.faceIndex, resolvedOptions, adapterOptions.script,
                adapterOptions.sourceRange, result.fontHandle.cacheKey,
                adapterOptions.fontGeneration, result.fontHandle.blob.sharedData);
        } else {
            result.shapedRun = HarfBuzzTextShaper::shapeFontBlob(text, result.fontHandle.blob.bytes(), result.fontHandle.blob.byteSize(), resolvedOptions,
                                                                adapterOptions.script, adapterOptions.sourceRange);
        }
        result.usedRealShaper = !result.shapedRun.empty();
    }

    if (!result.usedRealShaper && adapterOptions.allowFallback) {
        InlineItem item = InlineItem::textRun(text);
        item.sourceRange = adapterOptions.sourceRange;
        FallbackTextShaper fallback;
        result.shapedRun = fallback.shape(item, shaperOptions);
        result.usedFallback = true;
        result.backend = HarfBuzzAdapterBackend::FallbackTextShaper;
        if (!result.vendor.enabled) {
            result.diagnostic = "harfbuzz vendor disabled; fallback shaper used";
        } else if (!result.fontHandle.valid()) {
            result.diagnostic = "font handle unavailable; fallback shaper used";
        } else if (!result.request.canShape()) {
            result.diagnostic = "shaping request incomplete; fallback shaper used";
        } else {
            result.diagnostic = "harfbuzz returned no glyphs; fallback shaper used";
        }
    } else if (result.usedRealShaper) {
        result.usedFallback = false;
        result.backend = HarfBuzzAdapterBackend::RealHarfBuzz;
        result.diagnostic = "real harfbuzz shaper used";
    } else {
        result.diagnostic = "harfbuzz unavailable and fallback disabled";
    }

    return result;
}

}
