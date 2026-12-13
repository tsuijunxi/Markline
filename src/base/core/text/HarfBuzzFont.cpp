//
//  HarfBuzzFont.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzzFont.h"
#include "CacheKeyFormatting.h"
#include <utility>

namespace md {
namespace {

std::string fontCacheKey(const HarfBuzzFontRequest& request, const HarfBuzzFontLifecycleOptions& options, const HarfBuzzFontBlob& blob) {
    std::string key;
    key.reserve(request.familyName.size() + request.language.size() + 160 + options.variations.size() * 32 + (blob.variations ? blob.variations->size() * 32 : 0));
    cachekey::appendField(key, request.familyName);
    key.append("|style=").append(std::to_string(request.fontStyle));
    key.append("|size=").append(std::to_string(request.fontSize)).append("|lang=");
    cachekey::appendField(key, request.language);
    key.append("|source=");
    cachekey::appendField(key, blob.fingerprint);
    key.append("|face=").append(std::to_string(options.faceIndex));
    key.append("|scale=").append(std::to_string(options.xScale)).append("x").append(std::to_string(options.yScale));
    for (const auto& axis : options.variations) {
        key.append("|var=");
        cachekey::appendField(key, axis.tag);
        key.push_back(':');
        cachekey::appendDouble(key, axis.value);
    }
    if (blob.variations || !blob.applyFontTracking) {
        key.append("|tracking=").push_back(blob.applyFontTracking ? '1' : '0');
        if (blob.variations) for (const auto& axis : *blob.variations) {
            key.append("|instance=");
            cachekey::appendField(key, axis.tag);
            key.push_back(':');
            cachekey::appendDouble(key, axis.value);
        }
    }
    return key;
}

}

bool HarfBuzzFontBlob::isValid() const {
    return !familyName.empty() && unitsPerEm > 0 && (byteSize() > 0 || (face && !fingerprint.empty()));
}

const uint8_t* HarfBuzzFontBlob::bytes() const {
    return backing ? backing->data() : (sharedData ? sharedData->data() : data.data());
}

size_t HarfBuzzFontBlob::byteSize() const {
    return backing ? backing->size() : (sharedData ? sharedData->size() : data.size());
}

bool HarfBuzzFontBlob::sharesBackingWith(const HarfBuzzFontBlob& other) const {
    if (face && face == other.face) return true;
    if (backing || other.backing) return byteSize() > 0 && bytes() == other.bytes() && byteSize() == other.byteSize();
    return sharedData && sharedData == other.sharedData;
}

bool HarfBuzzFontHandle::valid() const {
    return blob.isValid() && !cacheKey.empty();
}

HarfBuzzFontHandle HarfBuzzFontHandle::prepare(const HarfBuzzFontRequest& request, HarfBuzzFontBlob blob, const HarfBuzzFontLifecycleOptions& options) {
    HarfBuzzFontHandle handle;
    handle.request = request;
    handle.blob = std::move(blob);
    handle.options = options;
    handle.options.faceIndex = handle.blob.faceIndex;
    handle.cacheKey = fontCacheKey(request, handle.options, handle.blob);

#if defined(DEBUG) && DEBUG
    if (!handle.blob.isValid()) handle.diagnostic = "font blob unavailable";
    else handle.diagnostic = "font handle ready";
#endif
    return handle;
}

const uint8_t* HarfBuzzRetainedFont::bytes() const {
    return backing ? backing->data() : (sharedData ? sharedData->data() : data.data());
}

size_t HarfBuzzRetainedFont::byteSize() const {
    return backing ? backing->size() : (sharedData ? sharedData->size() : data.size());
}

bool HarfBuzzRetainedFont::sharesBackingWith(const HarfBuzzRetainedFont& other) const {
    if (face && face == other.face) return true;
    if (backing || other.backing) return byteSize() > 0 && bytes() == other.bytes() && byteSize() == other.byteSize();
    return sharedData && sharedData == other.sharedData;
}

HarfBuzzRetainedFont HarfBuzzRetainedFont::retain(HarfBuzzFontHandle&& handle) {
    HarfBuzzRetainedFont retained;
    retained.sourceValid = handle.valid();
    retained.faceIndex = handle.options.faceIndex;
    retained.cacheKey = std::move(handle.cacheKey);
    retained.backing = std::move(handle.blob.backing);
    retained.sharedData = std::move(handle.blob.sharedData);
    retained.face = std::move(handle.blob.face);
    retained.data = std::move(handle.blob.data);
    return retained;
}

HarfBuzzFontBlob HarfBuzzFontBlob::fromBytes(const std::string& familyName, int fontStyle, int unitsPerEm, const std::vector<uint8_t>& data) {
    HarfBuzzFontBlob blob;
    blob.familyName = familyName;
    blob.fontStyle = fontStyle;
    blob.unitsPerEm = unitsPerEm;
    blob.data = data;
    return blob;
}

}
