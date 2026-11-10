//
//  AndroidFontCatalogHost_Android.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "AndroidFontCatalogRegistry.h"

namespace md {

class AndroidFontCatalogHost final {
public:
    static AndroidFontCatalogRegistry& registry();
    static AndroidFontCatalogSnapshot snapshot();
    static GenerationObserverNotification lastRolloverNotification();
};

}
