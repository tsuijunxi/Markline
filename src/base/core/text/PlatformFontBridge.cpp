//
//  PlatformFontBridge.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PlatformFontBridge.h"

namespace md {

bool PlatformProviderMetadata::valid() const {
    return platform != PlatformFontBridgeKind::Unknown && !fontProvider.empty() && !shapingProvider.empty() && !shapingVersion.empty() &&
           !bidiProvider.empty() && !bidiVersion.empty() && !fontEnvironmentId.empty() && !deviceIdentity.empty() && !fontCatalogFingerprint.empty() &&
           fontCatalogSnapshotGeneration > 0 && !fontCatalogSnapshotDigest.empty() && !captureSource.empty() && capturedAtRuntime;
}

const char* PlatformFontBridge::kindName(PlatformFontBridgeKind kind) {
    switch (kind) {
        case PlatformFontBridgeKind::Unknown: return "unknown";
        case PlatformFontBridgeKind::IOSCoreText: return "ios-coretext";
        case PlatformFontBridgeKind::AndroidTypeface: return "android-typeface";
        case PlatformFontBridgeKind::StaticFixture: return "static-fixture";
        case PlatformFontBridgeKind::PortableFontData: return "portable-font-data";
    }
    return "unknown";
}

bool PlatformFontBridge::isSnapshotCurrent(const PlatformProviderMetadata& metadata, uint64_t currentGeneration) {
    return metadata.valid() && currentGeneration > 0 && metadata.fontCatalogSnapshotGeneration == currentGeneration;
}

HarfBuzzFontRequest PlatformFontBridge::harfBuzzRequest(const PlatformFontBridgeRequest& request) {
    HarfBuzzFontRequest harfbuzzRequest;
    harfbuzzRequest.familyName = request.familyName;
    harfbuzzRequest.fontStyle = request.fontStyle;
    harfbuzzRequest.fontSize = request.fontSize;
    harfbuzzRequest.language = request.language;
    return harfbuzzRequest;
}

PlatformFontCoverageResult PlatformFontBridge::resolveCoverage(const PlatformFontCoverageRequest& request, const PlatformFontCoverageProvider& provider) {
    PlatformFontCoverageResult result;

    if (!provider) {
        result.request = request;
#if defined(DEBUG) && DEBUG
        result.diagnostic = "font coverage provider unavailable";
#endif
        return result;
    }

    result = provider(request);
    result.request = request;
#if defined(DEBUG) && DEBUG
    if (result.diagnostic.empty()) {
        if (!result.covered) result.diagnostic = "font misses codepoint";
        else result.diagnostic = "font covers codepoint";
    }
#endif
    return result;
}

}
