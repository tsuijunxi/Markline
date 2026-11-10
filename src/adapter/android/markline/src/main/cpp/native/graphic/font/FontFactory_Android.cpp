//
//  FontFactory_Android.cpp
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FontFactory_Android.h"
#include "Font_Android.h"
#include "TextLayout_Android.h"

namespace md {


std::shared_ptr<Font> FontFactory_Android::createFont(const std::string &name, int style, int size) {
    return std::make_shared<Font_Android>(name, style, size);
} // namespace md
   
std::shared_ptr<TextLayout> FontFactory_Android::createTextLayout(const std::string &string, const std::shared_ptr<Font>& font) {
    return std::make_shared<TextLayout_Android>(string, font);
}

}
