//
//  Font_iOS.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#if defined(__APPLE__)

#ifndef Font_iOS_h
#define Font_iOS_h

#include "Font.h"
#include <CoreText/CoreText.h>
#include <string>

namespace md {

class Font_iOS : public Font {
private:
    int size_ = 0;
    CTFontRef nativeFont_ = nullptr;

public:
    Font_iOS(const std::string& family, int style, int size);
    ~Font_iOS() override;

    int getSize() override;

    // Borrowed for the lifetime of this Font_iOS instance.
    CTFontRef nativeFont() const { return nativeFont_; }
};
}

#endif /* Font_iOS_h */

#endif  // __OS_iOS__
