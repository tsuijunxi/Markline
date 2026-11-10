//
//  CoreTextFontBlobBridge.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "CoreTextFontBlobBridge.h"

#include <sstream>

namespace md {

bool CoreTextFontBlobResult::exported() const {
    return status == CoreTextFontBlobStatus::Exported && blob.isValid();
}

std::string CoreTextFontBlobBridge::identityKey(const CoreTextFontBlobRequest& request) {
    std::ostringstream out;
    out << "coretext"
        << "|family=" << request.familyName << "|ps=" << request.postScriptName << "|style=" << request.fontStyle << "|size=" << request.fontSize
        << "|weight=" << request.weight << "|italic=" << (request.italic ? 1 : 0) << "|lang=" << request.language << "|platform=" << request.platformFontId;
    for (const auto& axis : request.variations) {
        out << "|var=" << axis.tag << ":" << axis.value;
    }
    return out.str();
}

PlatformProviderMetadata CoreTextFontBlobBridge::metadata(const CoreTextFontBlobRequest& request, const PlatformProviderMetadataCapture& capture) {
    PlatformProviderMetadata metadata = PlatformFontBridge::captureMetadata(platformRequest(request), capture);
    metadata.platform = PlatformFontBridgeKind::IOSCoreText;
    if (!capture) metadata.fontProvider = "CoreText";
    if (metadata.captureSource.empty()) metadata.captureSource = "runtime-provider-capture:CoreTextFontBlobBridge";
    return metadata;
}

PlatformFontBridgeRequest CoreTextFontBlobBridge::platformRequest(const CoreTextFontBlobRequest& request) {
    PlatformFontBridgeRequest bridge;
    bridge.kind = PlatformFontBridgeKind::IOSCoreText;
    bridge.familyName = request.familyName.empty() ? request.postScriptName : request.familyName;
    bridge.fontStyle = request.fontStyle;
    bridge.fontSize = request.fontSize;
    bridge.language = request.language;
    bridge.platformFontId = request.platformFontId.empty() ? request.postScriptName : request.platformFontId;
    return bridge;
}

HarfBuzzFontRequest CoreTextFontBlobBridge::harfBuzzRequest(const CoreTextFontBlobRequest& request) {
    return PlatformFontBridge::harfBuzzRequest(platformRequest(request));
}

CoreTextFontBlobResult CoreTextFontBlobBridge::exportBlob(const CoreTextFontBlobRequest& request, const CoreTextFontBlobProvider& provider) {
    CoreTextFontBlobResult result;
    result.request = request;
    result.fontIdentityKey = identityKey(request);

    if (request.familyName.empty() && request.postScriptName.empty()) {
        result.status = CoreTextFontBlobStatus::UnsupportedDescriptor;
        result.diagnostic = "CoreText descriptor must include familyName or postScriptName";
        return result;
    }

    if (!provider) {
        result.status = CoreTextFontBlobStatus::Unavailable;
        result.diagnostic = "CoreText font blob provider unavailable";
        return result;
    }

    result.blob = provider(request);
    result.status = result.blob.isValid() ? CoreTextFontBlobStatus::Exported : CoreTextFontBlobStatus::ExportFailed;
    result.diagnostic = result.exported() ? "CoreText font blob exported" : "CoreText provider returned invalid font blob";
    return result;
}

}
