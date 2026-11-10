//
//  HarfBuzzFont.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzzFont.h"

#include <sstream>

namespace md {
namespace {

std::string fontCacheKey(const HarfBuzzFontRequest& request, const HarfBuzzFontLifecycleOptions& options) {
    std::ostringstream out;
    out << request.familyName << "|style=" << request.fontStyle << "|size=" << request.fontSize << "|lang=" << request.language << "|face=" << options.faceIndex
        << "|scale=" << options.xScale << "x" << options.yScale;
    for (const auto& axis : options.variations) {
        out << "|var=" << axis.tag << ":" << axis.value;
    }
    return out.str();
}

}

bool HarfBuzzFontBlob::isValid() const {
    return !familyName.empty() && unitsPerEm > 0 && byteSize() > 0;
}

const uint8_t* HarfBuzzFontBlob::bytes() const {
    return sharedData ? sharedData->data() : data.data();
}

size_t HarfBuzzFontBlob::byteSize() const {
    return sharedData ? sharedData->size() : data.size();
}

bool HarfBuzzFontBlob::sharesBackingWith(const HarfBuzzFontBlob& other) const {
    return sharedData && sharedData == other.sharedData;
}

bool HarfBuzzFontHandle::valid() const {
    return blob.isValid() && !cacheKey.empty();
}

HarfBuzzFontHandle HarfBuzzFontHandle::prepare(const HarfBuzzFontRequest& request, const HarfBuzzFontBlob& blob, const HarfBuzzFontLifecycleOptions& options) {
    HarfBuzzFontHandle handle;
    handle.request = request;
    handle.blob = blob;
    handle.options = options;
    handle.options.faceIndex = blob.faceIndex;
    handle.cacheKey = fontCacheKey(request, handle.options);
    handle.diagnostic = blob.isValid() ? "font handle ready" : "font blob unavailable";
    return handle;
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
