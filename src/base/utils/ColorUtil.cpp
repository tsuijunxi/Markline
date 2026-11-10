//
//  ColorUtil.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ColorUtil.h"
#include "GraphicsFactory.h"
#include "Color.h"
#include "FactoryProvider.h"
#include <string>

namespace md {

ColorUtil& ColorUtil::Instance() {
    static ColorUtil _intance;
    return _intance;
}

ColorUtil::ColorUtil(): GRAPHICS_FACTORY(FactoryProvider::getInstance()->getGraphicsFactory()),
RED(GRAPHICS_FACTORY->createColor(255, 0, 0)),
BLACK(GRAPHICS_FACTORY->createColor(0, 0, 0)),
WHITE(GRAPHICS_FACTORY->createColor(255, 255, 255)),
BLUE(GRAPHICS_FACTORY->createColor(0, 0, 255)),
GREEN(GRAPHICS_FACTORY->createColor(0, 255, 0)),
CYAN(GRAPHICS_FACTORY->createColor(0, 255, 255)),
MAGENTA(GRAPHICS_FACTORY->createColor(255, 0, 255)),
YELLOW(GRAPHICS_FACTORY->createColor(255, 255, 0)) {}


std::shared_ptr<Color> ColorUtil::decode(const std::string &str) {
    int i = std::stoi(str);
    return GRAPHICS_FACTORY->createColor((i >> 16) & 0xFF, (i >> 8) & 0xFF, i & 0xFF);
}

}
