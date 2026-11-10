//
//  Font_Android.h
//  Markline
//
//  Created by tsuijunxi on 2026/04/04.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#ifndef MARKLINE_FONT_ANDROID_H
#define MARKLINE_FONT_ANDROID_H

#include <jni.h>
#include "Font.h"
#include <string>

namespace md {

class Font_Android : public Font {
private:
    jobject _javaFont = nullptr;
    int _size = 0;

public:
    Font_Android(const std::string& family, int style, int size);
    ~Font_Android() override = default;

    int getSize() override;

    jobject getJavaFont() const;
};
}

#endif
