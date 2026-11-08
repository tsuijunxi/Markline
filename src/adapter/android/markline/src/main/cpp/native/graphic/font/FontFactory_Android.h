//
//  FontFactory_Android.h
//  Markline
//
//  Created by tsuijunxi on 2023/04/04.
//
#ifndef MARKLINE_FONT_FACTORY_ANDROID_H
#define MARKLINE_FONT_FACTORY_ANDROID_H


#include "FontFactory.h"

namespace md {

class FontFactory_Android : public FontFactory {
public:
    std::shared_ptr<Font> createFont(const std::string &name, int style, int size) override;
    
    std::shared_ptr<TextLayout> createTextLayout(const std::string &string, const std::shared_ptr<Font>& font) override;
};

}

#endif
