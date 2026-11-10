//
//  AndroidFontAssetProvider_Android.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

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
