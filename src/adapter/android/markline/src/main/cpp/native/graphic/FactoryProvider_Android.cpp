//
//  FactoryProvider_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/03/24.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FactoryProvider_Android.h"
#include "FontFactory.h"
#include "GraphicsFactory.h"
#include "FontFactory_Android.h"
#include "GraphicsFactory_Android.h"

namespace md {

std::shared_ptr<FontFactory> FactoryProvider_Android::createFontFactory() {
    return std::make_shared<FontFactory_Android>();
}

std::shared_ptr<GraphicsFactory> FactoryProvider_Android::createGraphicsFactory() {
    return std::make_shared<GraphicsFactory_Android>();
}

std::shared_ptr<FactoryProvider> FactoryProvider::getInstance() {
    return std::make_shared<FactoryProvider_Android>();
}

} // namespace md
