//
//  HarfBuzzShapingRequest.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzzShapingRequest.h"
#include "CacheKeyFormatting.h"

#include <algorithm>
#include <utility>

namespace md {
namespace {

uint64_t fnv1a(const uint8_t* data, size_t size) {
    uint64_t hash = 1469598103934665603ull;
    for (size_t index = 0; index < size; ++index) {
        hash ^= static_cast<uint64_t>(data[index]);
        hash *= 1099511628211ull;
    }
    return hash;
}

std::vector<OpenTypeFeature> sortedFeatures(std::vector<OpenTypeFeature> features) {
    std::sort(features.begin(), features.end(), [](const OpenTypeFeature& lhs, const OpenTypeFeature& rhs) {
        return std::tie(lhs.tag, lhs.start, lhs.end, lhs.enabled) < std::tie(rhs.tag, rhs.start, rhs.end, rhs.enabled);
    });
    return features;
}

#if defined(DEBUG) && DEBUG
std::string directionName(TextDirection direction) {
    switch (direction) {
        case TextDirection::LeftToRight: return "ltr";
        case TextDirection::RightToLeft: return "rtl";
        case TextDirection::Neutral: return "neutral";
    }
    return "unknown";
}

std::string featurePolicyKey(const std::vector<OpenTypeFeature>& features) {
    std::string key;
    key.reserve(features.size() * 32);
    bool first = true;
    for (const auto& feature : features) {
        if (!first) key += ',';
        first = false;
        key.append(feature.tag).append(feature.enabled ? "=1@" : "=0@");
        key.append(std::to_string(feature.start)).append(":").append(std::to_string(feature.end));
    }
    return key;
}

std::string requestKey(const HarfBuzzShapingRequest& request) {
    const std::string features = featurePolicyKey(request.features);
    std::string key;
    key.reserve(request.familyName.size() + request.language.size() + request.script.size() + request.fontBlobFingerprint.size() + features.size() + 192);
    key.append("textBytes=").append(std::to_string(request.text.size()));
    key.append("|source=").append(std::to_string(request.sourceRange.start)).append("..").append(std::to_string(request.sourceRange.end));
    key.append("|family=").append(request.familyName);
    key.append("|style=").append(std::to_string(request.fontStyle)).append("|size=").append(std::to_string(request.fontSize));
    key.append("|lang=").append(request.language).append("|script=").append(request.script);
    key.append("|dir=").append(directionName(request.direction)).append("|face=").append(std::to_string(request.faceIndex));
    key.append("|scale=").append(std::to_string(request.xScale)).append("x").append(std::to_string(request.yScale));
    key.append("|font=").append(request.fontBlobFingerprint).append("|features=").append(features);
    return key;
}
#endif

}

bool HarfBuzzShapingRequest::canShape() const {
    return !text.empty() && !familyName.empty() && !fontBlobFingerprint.empty();
}

std::string HarfBuzzShapingRequest::computeFontBlobFingerprint(const HarfBuzzFontBlob& blob) {
    if (!blob.isValid()) return std::string();
    if (!blob.fingerprint.empty()) return blob.fingerprint;
    std::string key;
    key.reserve(blob.familyName.size() + 144 + (blob.variations ? blob.variations->size() * 32 : 0));
    cachekey::appendField(key, blob.familyName);
    key.append("|style=").append(std::to_string(blob.fontStyle));
    key.append("|upem=").append(std::to_string(blob.unitsPerEm)).append("|bytes=").append(std::to_string(blob.byteSize()));
    key.append("|fnv64=");
    cachekey::appendHex(key, fnv1a(blob.bytes(), blob.byteSize()), 16);
    if (blob.horizontalAdvances) {
        key.append("|metrics=");
        cachekey::appendHex(key, fnv1a(reinterpret_cast<const uint8_t*>(blob.horizontalAdvances->data()), blob.horizontalAdvances->size() * sizeof(double)), 16);
    }
    key.append("|tracking=").push_back(blob.applyFontTracking ? '1' : '0');
    if (blob.variations) for (const auto& axis : *blob.variations) {
        key.append("|var=");
        cachekey::appendField(key, axis.tag);
        key.push_back(':');
        cachekey::appendDouble(key, axis.value);
    }
    return key;
}

HarfBuzzShapingRequest HarfBuzzShapingRequest::build(const std::string& text, const TextShaperOptions& options, const HarfBuzzFontHandle& fontHandle,
    const std::string& script, SourceRange sourceRange) {
    HarfBuzzShapingRequest request;
    request.text = text;
    request.sourceRange = sourceRange;
    request.familyName = fontHandle.request.familyName.empty() ? options.fontName : fontHandle.request.familyName;
    request.fontStyle = fontHandle.request.fontStyle;
    request.fontSize = fontHandle.request.fontSize > 0 ? fontHandle.request.fontSize : options.fontSize;
    request.language = fontHandle.request.language.empty() ? options.language : fontHandle.request.language;
    request.script = script;
    request.direction = options.direction;
    request.faceIndex = fontHandle.options.faceIndex;
    request.xScale = fontHandle.options.xScale;
    request.yScale = fontHandle.options.yScale;
    request.fontBlobFingerprint = computeFontBlobFingerprint(fontHandle.blob);
    request.features = options.features;
    request.features.erase(std::remove_if(request.features.begin(), request.features.end(), [](const OpenTypeFeature& feature) {
        return feature.tag.empty();
    }), request.features.end());
    request.features = sortedFeatures(std::move(request.features));
#if defined(DEBUG) && DEBUG
    request.stableKey = requestKey(request);
#endif
    if (!request.canShape()) request.diagnostic = "missing text, font family, or font blob";
#if defined(DEBUG) && DEBUG
    else request.diagnostic = "shaping request ready";
#endif
    return request;
}

}
