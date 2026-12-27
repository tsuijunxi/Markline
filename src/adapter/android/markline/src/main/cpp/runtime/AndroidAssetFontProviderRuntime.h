//
//  AndroidAssetFontProviderRuntime.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidTypefaceBlobBridge.h"
#include "HarfBuzzFont.h"

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace md {

struct AndroidFontCoverage;

enum class AndroidAssetFontStatus {
    Ready,
    MissingAssetPath,
    ReaderUnavailable,
    ReadFailed,
    InvalidSfnt,
    InvalidFaceIndex,
    InvalidCoverage
};

// Only coverage failures need more detail than AndroidAssetFontStatus.
enum class AndroidFontCoverageFailure { None, InvalidGlyphCount, InvalidCmap, OutOfRangeGlyph };

struct AndroidOwnedFontBlob {
    AndroidTypefaceBlobRequest request;
    AndroidAssetFontStatus status = AndroidAssetFontStatus::ReadFailed;
    std::string stableFontId;
    std::shared_ptr<const FontData> storage;
    std::shared_ptr<const AndroidFontCoverage> coverage;
    // Immutable face/bytes only; mutable HarfBuzz fonts and buffers remain per call.
    std::shared_ptr<const HarfBuzzFontHandle> shapingFont;
    unsigned int faceIndex = 0;
    int unitsPerEm = 0;
    unsigned int glyphCount = 0;
    bool coverageProbeReady = false;
    bool cacheHit = false;
    AndroidFontCoverageFailure coverageFailure = AndroidFontCoverageFailure::None;

    // Static descriptions are generated on demand; no per-font string allocation.
    const char* diagnostic() const;

    bool ready() const;
    // Shares immutable bytes/face; the font file is not copied.
    HarfBuzzFontBlob harfBuzzBlob() const;
};

using AndroidFontAssetReader = std::function<std::vector<uint8_t>(const std::string& assetPath)>;

struct AndroidFontMapping {
    std::shared_ptr<const FontData> storage;
    // Only the platform mapper of immutable /system/fonts files may supply this.
    // All other mappings and reader fallbacks use the content fingerprint.
    std::string systemVersion;
};

using AndroidFontDataMapper = std::function<AndroidFontMapping(const AndroidTypefaceBlobRequest& request)>;

class AndroidAssetFontProviderRuntime {
public:
    explicit AndroidAssetFontProviderRuntime(AndroidFontAssetReader reader = AndroidFontAssetReader(), AndroidFontDataMapper mapper = AndroidFontDataMapper());

    AndroidOwnedFontBlob load(const AndroidTypefaceBlobRequest& request, bool requireContentId = false);
    bool covers(const AndroidOwnedFontBlob& font, int32_t codePoint) const;
    size_t cachedFontCount() const;
    void clear();

private:
    AndroidFontAssetReader reader;
    AndroidFontDataMapper mapper;
    mutable std::mutex mutex;
    // Live font snapshots own bytes; the lookup cache must not keep replaced fonts alive.
    std::unordered_map<std::string, std::weak_ptr<const FontData>> cache;
};

}
