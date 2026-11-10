//
//  PlatformFontBridge.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "HarfBuzzFont.h"

#include <cstdint>
#include <functional>
#include <string>

namespace md {

enum class PlatformFontBridgeKind {
    Unknown,
    IOSCoreText,
    AndroidTypeface,
    StaticFixture
};

struct PlatformFontBridgeRequest {
    PlatformFontBridgeKind kind = PlatformFontBridgeKind::Unknown;
    std::string familyName;
    int fontStyle = 0;
    int fontSize = 10;
    std::string language;
    std::string platformFontId;
    uint64_t fontGeneration = 0;
};

struct PlatformFontCoverageRequest {
    PlatformFontBridgeRequest font;
    int32_t codePoint = 0;
    std::string script;
};

struct PlatformFontCoverageResult {
    PlatformFontCoverageRequest request;
    bool covered = false;
    // The concrete font selected by the platform for this code point. When
    // present, shaping and painting must use this family instead of the
    // originally requested alias (for example, SystemFallback).
    std::string resolvedFamilyName;
    std::string diagnostic;
};

struct PlatformFontBridgeResult {
    PlatformFontBridgeRequest request;
    HarfBuzzFontBlob blob;
    bool resolved = false;
    std::string diagnostic;

    bool canShapeWithHarfBuzz() const;
};

struct PlatformProviderMetadata {
    PlatformFontBridgeKind platform = PlatformFontBridgeKind::Unknown;
    std::string fontProvider;
    std::string shapingProvider;
    std::string shapingVersion;
    std::string bidiProvider;
    std::string bidiVersion;
    std::string fontEnvironmentId;
    std::string deviceIdentity;
    std::string fontCatalogFingerprint;
    uint64_t fontCatalogSnapshotGeneration = 0;
    std::string fontCatalogSnapshotDigest;
    std::string captureSource;
    bool capturedAtRuntime = false;

    bool valid() const;
};

using PlatformProviderMetadataCapture = std::function<PlatformProviderMetadata(const PlatformFontBridgeRequest& request)>;
using PlatformFontBlobProvider = std::function<HarfBuzzFontBlob(const PlatformFontBridgeRequest& request)>;
using PlatformFontCoverageProvider = std::function<PlatformFontCoverageResult(const PlatformFontCoverageRequest& request)>;

class PlatformFontBridge final {
public:
    static const char* kindName(PlatformFontBridgeKind kind);
    static PlatformProviderMetadata captureMetadata(const PlatformFontBridgeRequest& request,
        const PlatformProviderMetadataCapture& capture = PlatformProviderMetadataCapture());
    static bool isSnapshotCurrent(const PlatformProviderMetadata& metadata, uint64_t currentGeneration);
    static HarfBuzzFontRequest harfBuzzRequest(const PlatformFontBridgeRequest& request);
    static PlatformFontBridgeResult resolveBlob(const PlatformFontBridgeRequest& request,
        const PlatformFontBlobProvider& provider = PlatformFontBlobProvider());
    static PlatformFontCoverageResult resolveCoverage(const PlatformFontCoverageRequest& request,
        const PlatformFontCoverageProvider& provider = PlatformFontCoverageProvider());
};

}
