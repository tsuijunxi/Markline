//
//  PlatformFontBridge.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "PlatformFontBridge.h"

#include "FriBidiVendor.h"
#include "HarfBuzzVendor.h"

#include <sstream>

namespace md {



bool PlatformProviderMetadata::valid() const {
    return platform != PlatformFontBridgeKind::Unknown && !fontProvider.empty() && !shapingProvider.empty() && !shapingVersion.empty() &&
           !bidiProvider.empty() && !bidiVersion.empty() && !fontEnvironmentId.empty() && !deviceIdentity.empty() && !fontCatalogFingerprint.empty() &&
           fontCatalogSnapshotGeneration > 0 && !fontCatalogSnapshotDigest.empty() && !captureSource.empty() && capturedAtRuntime;
}

PlatformProviderMetadata PlatformFontBridge::captureMetadata(const PlatformFontBridgeRequest& request, const PlatformProviderMetadataCapture& capture) {
    if (capture) {
        PlatformProviderMetadata metadata = capture(request);
        if (metadata.platform == PlatformFontBridgeKind::Unknown) metadata.platform = request.kind;
        return metadata;
    }

    PlatformProviderMetadata metadata;
    metadata.platform = request.kind;
    metadata.fontProvider = request.kind == PlatformFontBridgeKind::IOSCoreText ? "CoreText" :
        request.kind == PlatformFontBridgeKind::AndroidTypeface ? "AndroidTypeface" : "StaticFixture";
    const HarfBuzzVendorInfo harfBuzz = HarfBuzzVendor::info();
    const FriBidiVendorInfo friBidi = FriBidiVendor::info();
    metadata.shapingProvider = "HarfBuzz";
    metadata.shapingVersion = harfBuzz.targetVersion;
    metadata.bidiProvider = "FriBidi";
    metadata.bidiVersion = friBidi.targetVersion;
    metadata.fontEnvironmentId = request.platformFontId.empty() ? request.familyName : request.platformFontId;
    metadata.deviceIdentity = kindName(request.kind);
    metadata.fontCatalogFingerprint = "font-catalog|" + metadata.fontEnvironmentId + "|generation=" + std::to_string(request.fontGeneration);
    metadata.fontCatalogSnapshotGeneration = request.fontGeneration;
    metadata.fontCatalogSnapshotDigest = "font-catalog-snapshot|" + metadata.fontCatalogFingerprint;
    metadata.captureSource = "runtime-provider-capture:PlatformFontBridge";
    metadata.capturedAtRuntime = metadata.fontEnvironmentId.size() > 0 && harfBuzz.enabled && friBidi.enabled;
    return metadata;
}

bool PlatformFontBridgeResult::canShapeWithHarfBuzz() const {
    return resolved && blob.isValid();
}

const char* PlatformFontBridge::kindName(PlatformFontBridgeKind kind) {
    switch (kind) {
        case PlatformFontBridgeKind::Unknown: return "unknown";
        case PlatformFontBridgeKind::IOSCoreText: return "ios-coretext";
        case PlatformFontBridgeKind::AndroidTypeface: return "android-typeface";
        case PlatformFontBridgeKind::StaticFixture: return "static-fixture";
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

PlatformFontBridgeResult PlatformFontBridge::resolveBlob(const PlatformFontBridgeRequest& request, const PlatformFontBlobProvider& provider) {
    PlatformFontBridgeResult result;
    result.request = request;

    if (!provider) {
        result.diagnostic = "font blob provider unavailable";
        return result;
    }

    result.blob = provider(request);
    result.resolved = result.blob.isValid();
    result.diagnostic = result.resolved ? "font blob resolved" : "font blob invalid";
    return result;
}


PlatformFontCoverageResult PlatformFontBridge::resolveCoverage(const PlatformFontCoverageRequest& request, const PlatformFontCoverageProvider& provider) {
    PlatformFontCoverageResult result;

    if (!provider) {
        result.request = request;
        result.diagnostic = "font coverage provider unavailable";
        return result;
    }

    result = provider(request);
    result.request = request;
    if (result.diagnostic.empty()) {
        result.diagnostic = result.covered ? "font covers codepoint" : "font misses codepoint";
    }
    return result;
}

}
