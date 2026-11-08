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
