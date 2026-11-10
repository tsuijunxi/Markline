//
//  AndroidTypefaceBlobBridge.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "PlatformFontBridge.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace md {

enum class AndroidTypefaceBlobStatus {
    Unavailable,
    UnsupportedDescriptor,
    CoverageUnavailable,
    ExportFailed,
    Exported
};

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

struct AndroidTypefaceCoverageRequest {
    AndroidTypefaceBlobRequest font;
    int32_t codePoint = 0;
    std::string script;
};

struct AndroidTypefaceCoverageResult {
    AndroidTypefaceCoverageRequest request;
    bool covered = false;
    std::string fallbackFamily;
    std::string diagnostic;
};

struct AndroidTypefaceBlobResult {
    AndroidTypefaceBlobRequest request;
    AndroidTypefaceBlobStatus status = AndroidTypefaceBlobStatus::Unavailable;
    HarfBuzzFontBlob blob;
    std::string fontIdentityKey;
    std::string diagnostic;

    bool exported() const;
};

using AndroidTypefaceBlobProvider = std::function<HarfBuzzFontBlob(const AndroidTypefaceBlobRequest& request)>;
using AndroidTypefaceCoverageProvider = std::function<AndroidTypefaceCoverageResult(const AndroidTypefaceCoverageRequest& request)>;

class AndroidTypefaceBlobBridge final {
public:
    static std::string identityKey(const AndroidTypefaceBlobRequest& request);
    static std::string stableFontId(const AndroidTypefaceBlobRequest& request, const std::vector<uint8_t>& bytes);
    static PlatformFontBridgeRequest platformRequest(const AndroidTypefaceBlobRequest& request);
    static PlatformProviderMetadata metadata(const AndroidTypefaceBlobRequest& request,
        const PlatformProviderMetadataCapture& capture = PlatformProviderMetadataCapture());
    static HarfBuzzFontRequest harfBuzzRequest(const AndroidTypefaceBlobRequest& request);
    static PlatformFontCoverageRequest coverageRequest(const AndroidTypefaceCoverageRequest& request);
    static AndroidTypefaceBlobResult exportBlob(const AndroidTypefaceBlobRequest& request,
        const AndroidTypefaceBlobProvider& provider = AndroidTypefaceBlobProvider());
    static AndroidTypefaceCoverageResult resolveCoverage(const AndroidTypefaceCoverageRequest& request,
        const AndroidTypefaceCoverageProvider& provider = AndroidTypefaceCoverageProvider());
};

}
