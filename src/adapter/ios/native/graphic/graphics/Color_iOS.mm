//
//  Color_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "Color_iOS.h"

namespace md {

bool Color_iOS::equals(const Color& other) const noexcept {
    const auto* color = dynamic_cast<const Color_iOS*>(&other);
    return color && (_color == color->_color || (_color && color->_color && CGColorEqualToColor(_color, color->_color)));
}


Color_iOS::~Color_iOS() {
    if(_color) CFRelease(_color);
    _color = NULL;
}

Color_iOS::Color_iOS(unsigned int rgba) : Color_iOS(
    ((rgba >> 24) & 0xFF) / 255.0f,
    ((rgba >> 16) & 0xFF) / 255.0f,
    ((rgba >> 8) & 0xFF) / 255.0f ,
    (rgba & 0xFF) / 255.0f ) {
}

Color_iOS::Color_iOS(int r, int g, int b) : Color_iOS(r/255.f, g/255.f, b/255.f, 1.f) {
}

Color_iOS::Color_iOS(float r, float g, float b, float a) {
    CGFloat component[] = {r, g, b, a};
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    _color = CGColorCreate(rgb, component);
    CGColorSpaceRelease(rgb);
}

Color_iOS::Color_iOS(CGColorRef colorRef) {
    _color = colorRef;
    if(_color) CFRetain(_color);
}

}
