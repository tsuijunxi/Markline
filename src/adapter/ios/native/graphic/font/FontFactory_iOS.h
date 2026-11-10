//
//  FontFactory_iOS.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef FontFactory_iOS_h
#define FontFactory_iOS_h


#include "FontFactory.h"

namespace md {

class FontFactory_iOS : public FontFactory {
public:
    std::shared_ptr<Font> createFont(const std::string &name, int style, int size) override;
    
    std::shared_ptr<TextLayout> createTextLayout(const std::string &string, const std::shared_ptr<Font>& font) override;
};

}

#endif /* FontFactory_iOS_h */
