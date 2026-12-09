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

enum class AndroidAssetFontStatus {
    Ready,
    MissingAssetPath,
    ReaderUnavailable,
    ReadFailed,
    InvalidSfnt,
    InvalidFaceIndex,
    InvalidCoverage
};

struct AndroidOwnedFontBlob {
    AndroidTypefaceBlobRequest request;
    AndroidAssetFontStatus status = AndroidAssetFontStatus::ReadFailed;
    std::string stableFontId;
    std::shared_ptr<const std::vector<uint8_t>> storage;
    unsigned int faceIndex = 0;
    int unitsPerEm = 0;
    unsigned int glyphCount = 0;
    bool coverageProbeReady = false;
    bool cacheHit = false;
    std::string diagnostic;

    bool ready() const;
    HarfBuzzFontBlob harfBuzzBlob() const;
};

using AndroidFontAssetReader = std::function<std::vector<uint8_t>(const std::string& assetPath)>;

class AndroidAssetFontProviderRuntime {
public:
    explicit AndroidAssetFontProviderRuntime(AndroidFontAssetReader reader = AndroidFontAssetReader());

    AndroidOwnedFontBlob load(const AndroidTypefaceBlobRequest& request);
    bool covers(const AndroidOwnedFontBlob& font, int32_t codePoint) const;
    size_t cachedFontCount() const;
    void clear();

private:
    AndroidFontAssetReader reader;
    mutable std::mutex mutex;
    std::unordered_map<std::string, std::shared_ptr<const std::vector<uint8_t>>> cache;
};

}
