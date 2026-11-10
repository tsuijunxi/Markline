//
//  TextLayout_iOS.h
//  Markline
//
//  Created by tsuijunxi on 19/3/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#if defined(__APPLE__)

#ifndef TextLayout_iOS_h
#define TextLayout_iOS_h


#include "TextLayout.h"
#include "Font_iOS.h"
#include <CoreText/CoreText.h>


namespace md {

class TextLayout_iOS : public TextLayout {
private:
    std::string _src;
    std::shared_ptr<Font> _font;
    CTLineRef createLine() const;
public:
    TextLayout_iOS(const std::string& src, const std::shared_ptr<Font>& font);

    std::shared_ptr<Rectangle2D> getBounds() override;
    double getAdvanceWidth() override;
    double getAscent() override;
    double getDescent() override;
};

}
#endif /* TextLayout_iOS_h */
#endif  // __OS_iOS__
