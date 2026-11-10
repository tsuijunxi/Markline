//
//  FontFactory_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "FontFactory_iOS.h"
#include "Font_iOS.h"
#include "TextLayout_iOS.h"

namespace md {

std::shared_ptr<Font> FontFactory_iOS::createFont(const std::string& name, int style, int size) {
    return std::make_shared<Font_iOS>(name, style, size);
}

std::shared_ptr<TextLayout> FontFactory_iOS::createTextLayout(const std::string& string, const std::shared_ptr<Font>& font) {
    return std::make_shared<TextLayout_iOS>(string, font);
}

}
