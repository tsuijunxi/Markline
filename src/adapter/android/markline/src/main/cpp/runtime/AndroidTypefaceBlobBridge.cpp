//
//  AndroidTypefaceBlobBridge.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "AndroidTypefaceBlobBridge.h"

#include <sstream>
#include <cstdint>

namespace md {

namespace {

std::string primaryTypefaceName(const AndroidTypefaceBlobRequest& request) {
    if (!request.typefaceName.empty()) {
        return request.typefaceName;
    }
    if (!request.familyName.empty()) {
        return request.familyName;
    }
    return request.fallbackFamily;
}

}

bool AndroidTypefaceBlobResult::exported() const {
    return status == AndroidTypefaceBlobStatus::Exported && blob.isValid();
}

std::string AndroidTypefaceBlobBridge::identityKey(const AndroidTypefaceBlobRequest& request) {
    std::ostringstream out;
    out << "android-typeface"
        << "|family=" << request.familyName << "|typeface=" << request.typefaceName << "|asset=" << request.assetPath << "|fallback=" << request.fallbackFamily
        << "|style=" << request.fontStyle << "|size=" << request.fontSize << "|weight=" << request.weight << "|italic=" << (request.italic ? 1 : 0)
        << "|lang=" << request.language << "|identity=" << request.typefaceIdentity << "|face=" << request.faceIndex
        << "|generation=" << request.cacheGeneration;
    for (const auto& axis : request.variations) {
        out << "|var=" << axis.tag << ":" << axis.value;
    }
    return out.str();
}

std::string AndroidTypefaceBlobBridge::stableFontId(const AndroidTypefaceBlobRequest& request, const std::vector<uint8_t>& bytes) {
    uint64_t hash = 1469598103934665603ull;
    for (uint8_t byte : bytes) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    std::ostringstream out;
    out << "android-font:" << request.assetPath << ":face=" << request.faceIndex << ":style=" << request.fontStyle << ":content=" << std::hex << hash;
    return out.str();
}

PlatformProviderMetadata AndroidTypefaceBlobBridge::metadata(const AndroidTypefaceBlobRequest& request, const PlatformProviderMetadataCapture& capture) {
    PlatformProviderMetadata metadata = PlatformFontBridge::captureMetadata(platformRequest(request), capture);
    metadata.platform = PlatformFontBridgeKind::AndroidTypeface;
    if (!capture) metadata.fontProvider = "AndroidTypeface";
    if (metadata.captureSource.empty()) metadata.captureSource = "runtime-provider-capture:AndroidTypefaceBlobBridge";
    return metadata;
}

PlatformFontBridgeRequest AndroidTypefaceBlobBridge::platformRequest(const AndroidTypefaceBlobRequest& request) {
    PlatformFontBridgeRequest bridge;
    bridge.kind = PlatformFontBridgeKind::AndroidTypeface;
    bridge.familyName = primaryTypefaceName(request);
    bridge.fontStyle = request.fontStyle;
    bridge.fontSize = request.fontSize;
    bridge.language = request.language;
    bridge.platformFontId = request.typefaceIdentity.empty() ? request.assetPath : request.typefaceIdentity;
    return bridge;
}

HarfBuzzFontRequest AndroidTypefaceBlobBridge::harfBuzzRequest(const AndroidTypefaceBlobRequest& request) {
    return PlatformFontBridge::harfBuzzRequest(platformRequest(request));
}

PlatformFontCoverageRequest AndroidTypefaceBlobBridge::coverageRequest(const AndroidTypefaceCoverageRequest& request) {
    PlatformFontCoverageRequest coverage;
    coverage.font = platformRequest(request.font);
    coverage.codePoint = request.codePoint;
    coverage.script = request.script;
    return coverage;
}

AndroidTypefaceBlobResult AndroidTypefaceBlobBridge::exportBlob(const AndroidTypefaceBlobRequest& request, const AndroidTypefaceBlobProvider& provider) {
    AndroidTypefaceBlobResult result;
    result.request = request;
    result.fontIdentityKey = identityKey(request);

    if (primaryTypefaceName(request).empty() && request.assetPath.empty() && request.typefaceIdentity.empty()) {
        result.status = AndroidTypefaceBlobStatus::UnsupportedDescriptor;
        result.diagnostic = "Android Typeface descriptor must include familyName, typefaceName, fallbackFamily, assetPath, or typefaceIdentity";
        return result;
    }

    if (!provider) {
        result.status = AndroidTypefaceBlobStatus::Unavailable;
        result.diagnostic = "Android Typeface font blob provider unavailable";
        return result;
    }

    result.blob = provider(request);
    result.status = result.blob.isValid() ? AndroidTypefaceBlobStatus::Exported : AndroidTypefaceBlobStatus::ExportFailed;
    result.diagnostic = result.exported() ? "Android Typeface font blob exported" : "Android Typeface provider returned invalid font blob";
    return result;
}

AndroidTypefaceCoverageResult AndroidTypefaceBlobBridge::resolveCoverage(const AndroidTypefaceCoverageRequest& request,
    const AndroidTypefaceCoverageProvider& provider) {
    AndroidTypefaceCoverageResult result;
    result.request = request;

    if (!provider) {
        result.diagnostic = "Android Typeface coverage provider unavailable";
        return result;
    }

    result = provider(request);
    result.request = request;
    if (result.diagnostic.empty()) {
        result.diagnostic = result.covered ? "Android Typeface covers codepoint" : "Android Typeface misses codepoint";
    }
    return result;
}

}
