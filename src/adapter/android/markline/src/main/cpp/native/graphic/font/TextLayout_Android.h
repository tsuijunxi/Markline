//
//  TextLayout_Android.h
//  Markline
//
//  Created by tsuijunxi on 2023/04/04.
//

#ifndef TextLayout_iOS_h
#define TextLayout_iOS_h

#include "TextLayout.h"
#include "Font_Android.h"

namespace md {

class TextLayout_Android : public TextLayout {
private:
    std::string _src;
    std::shared_ptr<Font> _font;
public:
    TextLayout_Android(const std::string& src, const std::shared_ptr<Font>& font);
    
    virtual std::shared_ptr<Rectangle2D> getBounds() override;
    
};

}
#endif /* TextLayout_iOS_h */
