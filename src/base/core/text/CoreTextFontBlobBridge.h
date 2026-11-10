//
//  CoreTextFontBlobBridge.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "PlatformFontBridge.h"

#include <functional>
#include <string>
#include <vector>

namespace md {

enum class CoreTextFontBlobStatus {
    Unavailable,
    UnsupportedDescriptor,
    ExportFailed,
    Exported
};

struct CoreTextFontBlobRequest {
    std::string familyName;
    std::string postScriptName;
    int fontStyle = 0;
    int fontSize = 10;
    int weight = 400;
    bool italic = false;
    std::string language;
    std::string platformFontId;
    std::vector<FontVariationAxis> variations;
};

struct CoreTextFontBlobResult {
    CoreTextFontBlobRequest request;
    CoreTextFontBlobStatus status = CoreTextFontBlobStatus::Unavailable;
    HarfBuzzFontBlob blob;
    std::string fontIdentityKey;
    std::string diagnostic;

    bool exported() const;
};

using CoreTextFontBlobProvider = std::function<HarfBuzzFontBlob(const CoreTextFontBlobRequest& request)>;

class CoreTextFontBlobBridge final {
public:
    static std::string identityKey(const CoreTextFontBlobRequest& request);
    static PlatformFontBridgeRequest platformRequest(const CoreTextFontBlobRequest& request);
    static PlatformProviderMetadata metadata(const CoreTextFontBlobRequest& request,
        const PlatformProviderMetadataCapture& capture = PlatformProviderMetadataCapture());
    static HarfBuzzFontRequest harfBuzzRequest(const CoreTextFontBlobRequest& request);
    static CoreTextFontBlobResult exportBlob(const CoreTextFontBlobRequest& request, const CoreTextFontBlobProvider& provider = CoreTextFontBlobProvider());
};

}
