//
//  AndroidAssetFontProviderRuntime.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidAssetFontProviderRuntime.h"

#include "CacheKeyFormatting.h"
#include "HarfBuzzTextShaper.h"
#include "adapters/HarfBuzz.h"

#include <limits>
#include <memory>
#include <sstream>
#include <utility>

#include "hb.h"
#include "hb-ot.h"

namespace md {

struct AndroidDeferredFont {
    std::once_flag once;
    std::function<AndroidOwnedFontBlob()> load;
    AndroidOwnedFontBlob result;
};

const AndroidOwnedFontBlob& AndroidOwnedFontBlob::materialized() const {
    if (!deferred) return *this;
    std::call_once(deferred->once, [this] {
        deferred->result = deferred->load();
        deferred->load = {};
    });
    return deferred->result;
}

namespace {

std::string systemFontId(const AndroidTypefaceBlobRequest& request, const std::string& version) {
    std::string id = "android-system-v1:";
    cachekey::appendField(id, request.assetPath);
    cachekey::appendField(id, version);
    id.append(":face=").append(std::to_string(request.faceIndex));
    id.append(":style=").append(std::to_string(request.fontStyle));
    id.append(":weight=").append(std::to_string(request.weight));
    id.append(request.italic ? ":italic" : ":upright");
    for (const auto& axis : request.variations) {
        cachekey::appendField(id, axis.tag);
        cachekey::appendDouble(id, axis.value);
    }
    return id;
}

uint16_t readU16(const FontData& bytes, size_t offset, bool* ok) {
    if (offset + 2 > bytes.size()) { *ok = false; return 0; }
    return static_cast<uint16_t>((static_cast<uint16_t>(bytes[offset]) << 8) | bytes[offset + 1]);
}

uint32_t readU32(const FontData& bytes, size_t offset, bool* ok) {
    if (offset + 4 > bytes.size()) { *ok = false; return 0; }
    return (static_cast<uint32_t>(bytes[offset]) << 24) | (static_cast<uint32_t>(bytes[offset + 1]) << 16) | (static_cast<uint32_t>(bytes[offset + 2]) << 8) |
           static_cast<uint32_t>(bytes[offset + 3]);
}

bool tagEquals(const FontData& bytes, size_t offset, const char* tag) {
    return offset + 4 <= bytes.size() && bytes[offset] == static_cast<uint8_t>(tag[0]) && bytes[offset + 1] == static_cast<uint8_t>(tag[1]) &&
           bytes[offset + 2] == static_cast<uint8_t>(tag[2]) && bytes[offset + 3] == static_cast<uint8_t>(tag[3]);
}

int unitsPerEmForFace(const FontData& bytes, unsigned int faceIndex, AndroidAssetFontStatus* status) {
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

bool probeCoverage(const FontData& bytes, unsigned int faceIndex, unsigned int& glyphCount, AndroidFontCoverageFailure& failure) {
    glyphCount = 0;
    if (bytes.size() > std::numeric_limits<unsigned int>::max()) return false;
    using Blob = std::unique_ptr<hb_blob_t, decltype(&hb_blob_destroy)>;
    using Face = std::unique_ptr<hb_face_t, decltype(&hb_face_destroy)>;
    using Font = std::unique_ptr<hb_font_t, decltype(&hb_font_destroy)>;
    using Set = std::unique_ptr<hb_set_t, decltype(&hb_set_destroy)>;
    Blob blob(hb_blob_create(reinterpret_cast<const char*>(bytes.data()), static_cast<unsigned int>(bytes.size()),
        HB_MEMORY_MODE_READONLY, nullptr, nullptr), hb_blob_destroy);
    Face face(hb_face_create(blob.get(), faceIndex), hb_face_destroy);
    glyphCount = hb_face_get_glyph_count(face.get());
    failure = AndroidFontCoverageFailure::InvalidGlyphCount;
    if (glyphCount == 0) return false;

    Blob maxp(hb_face_reference_table(face.get(), HB_TAG('m', 'a', 'x', 'p')), hb_blob_destroy);
    unsigned int length = 0;
    const auto* data = reinterpret_cast<const uint8_t*>(hb_blob_get_data(maxp.get(), &length));
    if (!data || length < 6) return false;
    const uint32_t version = (static_cast<uint32_t>(data[0]) << 24) | (static_cast<uint32_t>(data[1]) << 16) |
        (static_cast<uint32_t>(data[2]) << 8) | data[3];
    const unsigned int declaredCount = (static_cast<unsigned int>(data[4]) << 8) | data[5];
    if ((version != 0x00005000 && version != 0x00010000) || (version == 0x00010000 && length < 32) ||
        declaredCount != glyphCount) return false;

    Blob cmap(hb_face_reference_table(face.get(), HB_TAG('c', 'm', 'a', 'p')), hb_blob_destroy);
    failure = AndroidFontCoverageFailure::InvalidCmap;
    data = reinterpret_cast<const uint8_t*>(hb_blob_get_data(cmap.get(), &length));
    if (!data || length < 4 || data[0] != 0 || data[1] != 0) return false;
    const unsigned int recordCount = (static_cast<unsigned int>(data[2]) << 8) | data[3];
    if (recordCount == 0 || recordCount > (length - 4) / 8) return false;

    // Collection uses HarfBuzz's sanitized, supported nominal cmap. Non-null
    // blob/face handles and a shaped glyph 0 do not establish usable coverage.
    Set unicodes(hb_set_create(), hb_set_destroy);
    hb_face_collect_unicodes(face.get(), unicodes.get());
    if (!hb_set_allocation_successful(unicodes.get()) || hb_set_is_empty(unicodes.get())) return false;
    Font font(hb_font_create(face.get()), hb_font_destroy);
    hb_ot_font_set_funcs(font.get());
    bool hasMapping = false;
    hb_codepoint_t scalar = HB_SET_VALUE_INVALID;
    while (hb_set_next(unicodes.get(), &scalar)) {
        hb_codepoint_t glyph = 0;
        if (!hb_font_get_nominal_glyph(font.get(), scalar, &glyph) || glyph == 0) continue;
        if (glyph >= glyphCount) {
            failure = AndroidFontCoverageFailure::OutOfRangeGlyph;
            return false;
        }
        hasMapping = true;
    }
    if (hasMapping) failure = AndroidFontCoverageFailure::None;
    return hasMapping;
}

}

bool AndroidOwnedFontBlob::ready() const {
    return status == AndroidAssetFontStatus::Ready && storage && !storage->empty() && !stableFontId.empty() && unitsPerEm > 0 &&
        glyphCount > 0 && coverageProbeReady;
}

HarfBuzzFontBlob AndroidOwnedFontBlob::harfBuzzBlob() const {
    if (!ready()) return {};
    HarfBuzzFontBlob blob;
    blob.familyName = request.familyName.empty() ? request.typefaceName : request.familyName;
    blob.fontStyle = request.fontStyle;
    blob.unitsPerEm = unitsPerEm;
    blob.faceIndex = faceIndex;
    blob.fingerprint = stableFontId;
    blob.backing = storage;
    if (shapingFont && shapingFont->blob.backing == storage && shapingFont->options.faceIndex == faceIndex) {
        blob.face = shapingFont->blob.face;
    }
    return blob;
}

const char* AndroidOwnedFontBlob::diagnostic() const {
    switch (status) {
        case AndroidAssetFontStatus::MissingAssetPath: return "asset font requires a path";
        case AndroidAssetFontStatus::ReaderUnavailable: return "Android asset reader unavailable";
        case AndroidAssetFontStatus::ReadFailed: return "Android asset font read failed";
        case AndroidAssetFontStatus::InvalidSfnt:
        case AndroidAssetFontStatus::InvalidFaceIndex: return "Android asset is not a usable SFNT face";
        case AndroidAssetFontStatus::InvalidCoverage:
            switch (coverageFailure) {
                case AndroidFontCoverageFailure::InvalidGlyphCount: return "Android font maxp has no usable glyph count";
                case AndroidFontCoverageFailure::InvalidCmap: return "Android font cmap is missing, malformed or has no supported nominal mappings";
                case AndroidFontCoverageFailure::OutOfRangeGlyph: return "Android font cmap references a glyph outside maxp glyph count";
                case AndroidFontCoverageFailure::None: return "Android font coverage probe failed";
            }
            break;
        case AndroidAssetFontStatus::Ready:
#if defined(DEBUG) && DEBUG
            return cacheHit ? "Android asset font cache hit" : "Android asset font loaded";
#else
            return "";
#endif
    }
    return "Android font coverage probe failed";
}

AndroidAssetFontProviderRuntime::AndroidAssetFontProviderRuntime(AndroidFontAssetReader reader, AndroidFontDataMapper mapper,
    AndroidFontVersionReader versionReader)
    : reader(std::move(reader)), mapper(std::move(mapper)), versionReader(std::move(versionReader)) {}

AndroidOwnedFontBlob AndroidAssetFontProviderRuntime::catalogFallback(const AndroidTypefaceBlobRequest& request) {
    if (!versionReader || !mapper) return load(request);
    auto version = versionReader(request);
    if (version.empty()) return load(request);
    AndroidOwnedFontBlob pending;
    pending.request = request;
    pending.faceIndex = request.faceIndex;
    pending.stableFontId = systemFontId(request, version);
    pending.deferred = std::make_shared<AndroidDeferredFont>();
    // A snapshot can outlive its registry. Capture the mapper, never the runtime.
    pending.deferred->load = [request, map = mapper, id = pending.stableFontId] {
        AndroidAssetFontProviderRuntime isolated({}, map);
        auto font = isolated.load(request);
        // Reject a changed file rather than drawing it under a stale identity.
        if (font.stableFontId != id) return AndroidOwnedFontBlob{};
        return font;
    };
    return pending;
}

AndroidOwnedFontBlob AndroidAssetFontProviderRuntime::load(const AndroidTypefaceBlobRequest& request, bool requireContentId) {
    AndroidOwnedFontBlob result;
    result.request = request;
    result.faceIndex = request.faceIndex;
    if (request.assetPath.empty()) {
        result.status = AndroidAssetFontStatus::MissingAssetPath;
        return result;
    }
    if (!reader && !mapper) {
        result.status = AndroidAssetFontStatus::ReaderUnavailable;
        return result;
    }

    auto mapping = mapper ? mapper(request) : AndroidFontMapping{};
    auto storage = std::move(mapping.storage);
    const bool useVersion = storage && !requireContentId && !mapping.systemVersion.empty();
    if (!storage && reader) storage = FontData::fromVector(std::make_shared<const std::vector<uint8_t>>(reader(request.assetPath)));
    if (!storage || storage->empty()) {
        result.status = AndroidAssetFontStatus::ReadFailed;
        return result;
    }
    const auto& bytes = *storage;
    result.stableFontId = useVersion ? systemFontId(request, mapping.systemVersion)
                                     : AndroidTypefaceBlobBridge::stableFontId(request, bytes.data(), bytes.size());
    result.status = AndroidAssetFontStatus::Ready;
    result.unitsPerEm = unitsPerEmForFace(bytes, request.faceIndex, &result.status);
    if (result.status != AndroidAssetFontStatus::Ready) {
        return result;
    }
    result.coverageProbeReady = probeCoverage(bytes, request.faceIndex, result.glyphCount, result.coverageFailure);
    if (!result.coverageProbeReady) {
        result.status = AndroidAssetFontStatus::InvalidCoverage;
        return result;
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (auto it = cache.begin(); it != cache.end();) {
            if (it->second.expired()) it = cache.erase(it);
            else ++it;
        }
        const auto found = cache.find(result.stableFontId);
        if (found != cache.end()) result.storage = found->second.lock();
        result.cacheHit = static_cast<bool>(result.storage);
        if (!result.storage) {
            result.storage = std::move(storage);
            cache[result.stableFontId] = result.storage;
        }
    }
    auto blob = result.harfBuzzBlob();
    blob.face = adapters::makeHarfBuzzFaceFromData(result.storage, result.faceIndex);
    HarfBuzzFontRequest shapingRequest;
    shapingRequest.familyName = blob.familyName;
    shapingRequest.fontStyle = blob.fontStyle;
    shapingRequest.fontSize = request.fontSize;
    shapingRequest.language = request.language;
    result.shapingFont = std::make_shared<const HarfBuzzFontHandle>(HarfBuzzFontHandle::prepare(shapingRequest, std::move(blob)));
    return result;
}

bool AndroidAssetFontProviderRuntime::covers(const AndroidOwnedFontBlob& candidate, int32_t codePoint) const {
    if (codePoint < 0 || codePoint > 0x10ffff || (codePoint >= 0xd800 && codePoint <= 0xdfff)) return false;
    const auto& font = candidate.materialized();
    if (!font.ready()) return false;
    const auto& handle = font.shapingFont;
    if (handle && handle->blob.face && handle->blob.backing == font.storage && handle->options.faceIndex == font.faceIndex)
        return adapters::harfBuzzFaceCoversCodePoint(handle->blob.face, codePoint);
    return HarfBuzzTextShaper::fontCoversCodePoint(font.storage->data(), font.storage->size(), codePoint, font.faceIndex);
}

size_t AndroidAssetFontProviderRuntime::cachedFontCount() const {
    std::lock_guard<std::mutex> lock(mutex);
    size_t live = 0;
    for (const auto& entry : cache) if (!entry.second.expired()) ++live;
    return live;
}

void AndroidAssetFontProviderRuntime::clear() {
    std::lock_guard<std::mutex> lock(mutex);
    cache.clear();
}

}
