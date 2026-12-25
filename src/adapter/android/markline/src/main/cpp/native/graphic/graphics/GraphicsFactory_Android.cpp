//
//  GraphicsFactory_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "GraphicsFactory_Android.h"
#include "Color_Android.h"
#include "Graphics2D_Android.h"

#include <memory>

namespace md {

bool GraphicsFactory_Android::prepareRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image) {
    return Graphics2D_Android::prepareRasterImage(image);
}

GraphicsFactory_Android::GraphicsFactory_Android() {
    
}

std::shared_ptr<Color> GraphicsFactory_Android::createColor(int red, int green, int blue) {
    return std::make_shared<Color_Android>(red, green, blue);
}

std::shared_ptr<Color> GraphicsFactory_Android::createColor(int red, int green, int blue, int alpha) {
    const uint32_t argb = (static_cast<uint32_t>(alpha) & 0xffu) << 24 | (static_cast<uint32_t>(red) & 0xffu) << 16
        | (static_cast<uint32_t>(green) & 0xffu) << 8 | (static_cast<uint32_t>(blue) & 0xffu);
    return std::make_shared<Color_Android>(argb);
}

} // namespace md
