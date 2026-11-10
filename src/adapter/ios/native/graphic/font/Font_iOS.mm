//
//  Font_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "Font_iOS.h"
#include "PlatformFontProvider_iOS.h"

namespace md {

Font_iOS::Font_iOS(const std::string& family, int style, int size) : size_(size) {
    nativeFont_ = PlatformFontProvider::createFont(family, style, size);
}

Font_iOS::~Font_iOS() {
    if (nativeFont_) CFRelease(nativeFont_);
}

int Font_iOS::getSize() {
    return size_;
}

} // namespace md
