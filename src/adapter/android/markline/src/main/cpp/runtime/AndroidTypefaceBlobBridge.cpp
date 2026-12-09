//
//  AndroidTypefaceBlobBridge.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidTypefaceBlobBridge.h"
#include "CacheKeyFormatting.h"

namespace md {

std::string AndroidTypefaceBlobBridge::stableFontId(const AndroidTypefaceBlobRequest& request, const std::vector<uint8_t>& bytes) {
    uint64_t hash = 1469598103934665603ull;
    for (uint8_t byte : bytes) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    std::string id;
    id.reserve(request.assetPath.size() + 80);
    id.append("android-font:").append(request.assetPath).append(":face=").append(std::to_string(request.faceIndex));
    id.append(":style=").append(std::to_string(request.fontStyle)).append(":content=");
    cachekey::appendHex(id, hash);
    return id;
}

} // namespace md
