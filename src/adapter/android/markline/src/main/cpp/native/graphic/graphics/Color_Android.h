//
//  Color_Android.h
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once


#include "Color.h"

namespace md {

class Color_Android : public Color {
public:
    int argb;
    ~Color_Android();
    Color_Android(unsigned int argb);
    Color_Android(int r, int g, int b);
    bool equals(const Color& other) const noexcept override;
};

}
