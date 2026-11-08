#pragma once

#include "AndroidAssetFontProviderRuntime.h"

namespace md {

class AndroidPlatformFontProvider final {
public:
    static AndroidFontAssetReader assetReader();
    static AndroidAssetFontProviderRuntime& runtime();
    static AndroidOwnedFontBlob load(const AndroidTypefaceBlobRequest& request);
    static PlatformProviderMetadata metadata(const AndroidTypefaceBlobRequest& request);
    static bool covers(const AndroidOwnedFontBlob& font, int32_t codePoint);
    static void clearCache();
};

}
