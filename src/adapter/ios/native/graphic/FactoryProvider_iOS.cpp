//
//  FactoryProvider_iOS.cpp
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FontFactory.h"
#include "GraphicsFactory.h"
#include "FactoryProvider_iOS.h"
#include "FontFactory_iOS.h"
#include "GraphicsFactory_iOS.h"


namespace md {

std::shared_ptr<FontFactory> FactoryProvider_iOS::createFontFactory() {
    return std::make_shared<FontFactory_iOS>();
}

std::shared_ptr<GraphicsFactory> FactoryProvider_iOS::createGraphicsFactory() {
    return std::make_shared<GraphicsFactory_iOS>();
}

std::shared_ptr<FactoryProvider> FactoryProvider::getInstance() {
    return std::make_shared<FactoryProvider_iOS>();
}

} // namespace md
