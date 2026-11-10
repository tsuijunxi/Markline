//
//  FontFactory.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <string>
#include <cstdint>
#include <memory>


namespace md { class Font; }
namespace md { class TextLayout; }

namespace md {

class FontFactory {
public:
    virtual ~FontFactory() = default;

    virtual std::shared_ptr<Font> createFont(const std::string &name, int style, int size) = 0;
    
    virtual std::shared_ptr<TextLayout> createTextLayout(const std::string &string, const std::shared_ptr<Font>& font) = 0;
    
};
}
