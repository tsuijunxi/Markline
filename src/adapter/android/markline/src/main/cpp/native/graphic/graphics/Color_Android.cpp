//
//  Color_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "Color_Android.h"

namespace md {

bool Color_Android::equals(const Color& other) const noexcept {
    const auto* color = dynamic_cast<const Color_Android*>(&other);
    return color && argb == color->argb;
}


Color_Android::~Color_Android() {
}

Color_Android::Color_Android(unsigned int argb)  {
    this->argb = argb;
}

Color_Android::Color_Android(int r, int g, int b) {
    unsigned ret = (0xFF << 24) | (r & 0xFF) << 16 | (g & 0xFF) << 8 | (b & 0xFF);
    this->argb = ret;
}

}
