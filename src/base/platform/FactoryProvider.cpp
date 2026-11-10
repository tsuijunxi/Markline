//
//  FactoryProvider.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FactoryProvider.h"

namespace md {

FactoryProvider::FactoryProvider() {
}

std::shared_ptr<FontFactory> FactoryProvider::getFontFactory() {
    if (fontFactory == nullptr) {
        fontFactory = createFontFactory();
    }
    return fontFactory;
}

std::shared_ptr<GraphicsFactory> FactoryProvider::getGraphicsFactory() {
    if (graphicsFactory == nullptr) {
        graphicsFactory = createGraphicsFactory();
    }
    return graphicsFactory;
}

}
