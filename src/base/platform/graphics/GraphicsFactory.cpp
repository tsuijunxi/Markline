//
//  GraphicsFactory.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "GraphicsFactory.h"
#include "Color.h"
#include "FactoryProvider.h"

namespace md {
std::shared_ptr<Color> GraphicsFactory::createColor(int rgb) {
    int red = (rgb >> 16) & 0xFF;
    int green = (rgb >> 8) & 0xFF;
    int blue = (rgb >> 0) & 0xFF;
    return createColor(red, green, blue);
    
}

std::shared_ptr<Color> GraphicsFactory::createColor(double r, double g, double b) {
    return createColor(static_cast<int>(r * 255), static_cast<int>(g * 255), static_cast<int>(b * 255));
}

std::shared_ptr<Color> GraphicsFactory::createColor(double r, double g, double b, double a) {
    return createColor(static_cast<int>(r * 255), static_cast<int>(g * 255), static_cast<int>(b * 255), static_cast<int>(a * 255));
}

std::shared_ptr<Color> GraphicsFactory::createColor(int rgba, bool hasAlpha) {
    if (!hasAlpha) {
        return createColor(rgba);
    }
    int alpha = (rgba >> 24) & 0xFF;
    int red = (rgba >> 16) & 0xFF;
    int green = (rgba >> 8) & 0xFF;
    int blue = (rgba >> 0) & 0xFF;
    return createColor(red, green, blue, alpha);
    
}

}

