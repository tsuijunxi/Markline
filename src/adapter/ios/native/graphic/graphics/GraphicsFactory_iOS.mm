//
//  GraphicsFactory_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "GraphicsFactory_iOS.h"
#include "Color_iOS.h"
#include "Graphics2D_iOS.h"

#include <memory>


namespace md {

bool GraphicsFactory_iOS::prepareRasterImage(const std::shared_ptr<const CustomElementRasterImage>& image) {
    return Graphics2D_iOS::prepareRasterImage(image);
}

GraphicsFactory_iOS::GraphicsFactory_iOS() {
    
}

std::shared_ptr<Color> GraphicsFactory_iOS::createColor(int red, int green, int blue) {
    return std::make_shared<Color_iOS>(red, green, blue);
}

std::shared_ptr<Color> GraphicsFactory_iOS::createColor(int red, int green, int blue, int alpha) {
    return std::make_shared<Color_iOS>(red / 255.f, green / 255.f, blue / 255.f, alpha / 255.f);
}

} // namespace md
