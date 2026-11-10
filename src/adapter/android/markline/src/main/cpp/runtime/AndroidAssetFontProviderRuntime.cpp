//
//  AndroidAssetFontProviderRuntime.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidAssetFontProviderRuntime.h"

#include "HarfBuzzTextShaper.h"

#include <sstream>
#include <utility>

namespace md {
namespace {

uint16_t readU16(const std::vector<uint8_t>& bytes, size_t offset, bool* ok) {
    if (offset + 2 > bytes.size()) { *ok = false; return 0; }
    return static_cast<uint16_t>((static_cast<uint16_t>(bytes[offset]) << 8) | bytes[offset + 1]);
}

uint32_t readU32(const std::vector<uint8_t>& bytes, size_t offset, bool* ok) {
    if (offset + 4 > bytes.size()) { *ok = false; return 0; }
    return (static_cast<uint32_t>(bytes[offset]) << 24) | (static_cast<uint32_t>(bytes[offset + 1]) << 16) | (static_cast<uint32_t>(bytes[offset + 2]) << 8) |
           static_cast<uint32_t>(bytes[offset + 3]);
}

bool tagEquals(const std::vector<uint8_t>& bytes, size_t offset, const char* tag) {
    return offset + 4 <= bytes.size() && bytes[offset] == static_cast<uint8_t>(tag[0]) && bytes[offset + 1] == static_cast<uint8_t>(tag[1]) &&
           bytes[offset + 2] == static_cast<uint8_t>(tag[2]) && bytes[offset + 3] == static_cast<uint8_t>(tag[3]);
}

int unitsPerEmForFace(const std::vector<uint8_t>& bytes, unsigned int faceIndex, AndroidAssetFontStatus* status) {
    bool ok = true;
    size_t sfntOffset = 0;
    if (tagEquals(bytes, 0, "ttcf")) {
        const uint32_t faceCount = readU32(bytes, 8, &ok);
        if (!ok || faceIndex >= faceCount) { *status = AndroidAssetFontStatus::InvalidFaceIndex; return 0; }
        sfntOffset = readU32(bytes, 12 + static_cast<size_t>(faceIndex) * 4, &ok);
    } else if (faceIndex != 0) {
        *status = AndroidAssetFontStatus::InvalidFaceIndex;
        return 0;
    }
    if (!ok || sfntOffset + 12 > bytes.size()) { *status = AndroidAssetFontStatus::InvalidSfnt; return 0; }
    const bool validSignature = (bytes[sfntOffset] == 0 && bytes[sfntOffset + 1] == 1 && bytes[sfntOffset + 2] == 0 && bytes[sfntOffset + 3] == 0) ||
                                tagEquals(bytes, sfntOffset, "OTTO") || tagEquals(bytes, sfntOffset, "true") || tagEquals(bytes, sfntOffset, "typ1");
    if (!validSignature) { *status = AndroidAssetFontStatus::InvalidSfnt; return 0; }
    const uint16_t tableCount = readU16(bytes, sfntOffset + 4, &ok);
    for (uint16_t index = 0; ok && index < tableCount; ++index) {
        const size_t record = sfntOffset + 12 + static_cast<size_t>(index) * 16;
        if (record + 16 > bytes.size()) { ok = false; break; }
        if (!tagEquals(bytes, record, "head")) continue;
        const uint32_t headOffset = readU32(bytes, record + 8, &ok);
        const uint32_t headLength = readU32(bytes, record + 12, &ok);
        if (!ok || headLength < 20 || static_cast<size_t>(headOffset) + 20 > bytes.size()) break;
        const int units = readU16(bytes, static_cast<size_t>(headOffset) + 18, &ok);
        if (ok && units >= 16 && units <= 16384) return units;
        break;
    }
    *status = AndroidAssetFontStatus::InvalidSfnt;
    return 0;
}

}

bool AndroidOwnedFontBlob::ready() const {
    return status == AndroidAssetFontStatus::Ready && storage && !storage->empty() && !stableFontId.empty() && unitsPerEm > 0;
}

HarfBuzzFontBlob AndroidOwnedFontBlob::harfBuzzBlob() const {
    if (!ready()) return {};
    return HarfBuzzFontBlob::fromBytes(request.familyName.empty() ? request.typefaceName : request.familyName, request.fontStyle, unitsPerEm, *storage);
}

AndroidAssetFontProviderRuntime::AndroidAssetFontProviderRuntime(AndroidFontAssetReader reader) : reader(std::move(reader)) {}

AndroidOwnedFontBlob AndroidAssetFontProviderRuntime::load(const AndroidTypefaceBlobRequest& request) {
    AndroidOwnedFontBlob result;
    result.request = request;
    result.faceIndex = request.faceIndex;
    if (request.assetPath.empty()) {
        result.status = AndroidAssetFontStatus::MissingAssetPath;
        result.diagnostic = "asset font requires a path";
        return result;
    }
    if (!reader) {
        result.status = AndroidAssetFontStatus::ReaderUnavailable;
        result.diagnostic = "Android asset reader unavailable";
        return result;
    }

    std::vector<uint8_t> bytes = reader(request.assetPath);
    if (bytes.empty()) {
        result.status = AndroidAssetFontStatus::ReadFailed;
        result.diagnostic = "Android asset font read failed";
        return result;
    }
    result.stableFontId = AndroidTypefaceBlobBridge::stableFontId(request, bytes);
    result.status = AndroidAssetFontStatus::Ready;
    result.unitsPerEm = unitsPerEmForFace(bytes, request.faceIndex, &result.status);
    if (result.status != AndroidAssetFontStatus::Ready) {
        result.diagnostic = "Android asset is not a usable SFNT face";
        return result;
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        const auto found = cache.find(result.stableFontId);
        if (found != cache.end()) {
            result.storage = found->second;
            result.cacheHit = true;
        } else {
            result.storage = std::make_shared<const std::vector<uint8_t>>(std::move(bytes));
            cache[result.stableFontId] = result.storage;
        }
    }
    result.diagnostic = result.cacheHit ? "Android asset font cache hit" : "Android asset font loaded";
    return result;
}

bool AndroidAssetFontProviderRuntime::covers(const AndroidOwnedFontBlob& font, int32_t codePoint) const {
    return font.ready() && HarfBuzzTextShaper::fontCoversCodePoint(font.storage->data(), font.storage->size(), codePoint, font.faceIndex);
}

size_t AndroidAssetFontProviderRuntime::cachedFontCount() const {
    std::lock_guard<std::mutex> lock(mutex);
    return cache.size();
}

void AndroidAssetFontProviderRuntime::clear() {
    std::lock_guard<std::mutex> lock(mutex);
    cache.clear();
}

}
