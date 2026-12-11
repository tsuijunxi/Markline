//
//  AndroidTypefaceBlobBridge.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "FontTypes.h"

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

namespace md {

struct AndroidTypefaceBlobRequest {
    std::string familyName;
    std::string typefaceName;
    std::string assetPath;
    std::string fallbackFamily;
    int fontStyle = 0;
    int fontSize = 10;
    int weight = 400;
    bool italic = false;
    std::string language;
    std::string typefaceIdentity;
    uint64_t cacheGeneration = 0;
    unsigned int faceIndex = 0;
    std::vector<FontVariationAxis> variations;
};

// Internal Android font-file identity used by the asset loader's byte cache.
class AndroidTypefaceBlobBridge final {
public:
    static std::string stableFontId(const AndroidTypefaceBlobRequest& request, const std::vector<uint8_t>& bytes);
    static std::string stableFontId(const AndroidTypefaceBlobRequest& request, const uint8_t* bytes, size_t size);
};

} // namespace md
