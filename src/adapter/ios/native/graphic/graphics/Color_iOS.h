//
//  Color_iOS.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#if defined(__APPLE__)

#ifndef Color_iOS_h
#define Color_iOS_h


#include "Color.h"
#include <CoreGraphics/CoreGraphics.h>

namespace md {

class Color_iOS : public Color {
public:
    CGColorRef _color;
    ~Color_iOS();
    Color_iOS(unsigned int rgba);
    Color_iOS(int r, int g, int b);
    Color_iOS(float r, float g, float b, float a);
    Color_iOS(CGColorRef colorRef);
    bool equals(const Color& other) const noexcept override;
};

}

#endif /* Color_iOS_h */
#endif  // __OS_iOS__
