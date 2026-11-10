//
//  TextLayout_iOS.mm
//  Markline
//
//  Created by tsuijunxi on 2026/12/18.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TextLayout_iOS.h"
#include "Rectangle2D_iOS.h"
#include "Font_iOS.h"
#import <CoreText/CoreText.h>

namespace md {

TextLayout_iOS::TextLayout_iOS(const std::string& src, const std::shared_ptr<Font>& font) : _src(src), _font(font) {}

CTLineRef TextLayout_iOS::createLine() const {
    NSString *text = [NSString stringWithCString:_src.c_str() encoding:NSUTF8StringEncoding];
    if (!text) return nullptr;

    const std::shared_ptr<Font_iOS> iosFont = std::dynamic_pointer_cast<Font_iOS>(_font);
    if (!iosFont || !iosFont->nativeFont()) return nullptr;
    NSDictionary *attributes = @{(__bridge NSString *)kCTFontAttributeName: (__bridge id)iosFont->nativeFont()};
    NSAttributedString *attributed = [[NSAttributedString alloc] initWithString:text attributes:attributes];
    return CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)attributed);
}

std::shared_ptr<Rectangle2D> TextLayout_iOS::getBounds() {
    CTLineRef line = createLine();
    if (!line) return std::make_shared<Rectangle2D_iOS>(0, 0, 0, 0);
    CGFloat ascent = 0.0;
    CGFloat descent = 0.0;
    CGFloat leading = 0.0;
    const double width = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
    CFRelease(line);
    return std::make_shared<Rectangle2D_iOS>(0.0, -ascent, width, ascent + descent + leading);
}

double TextLayout_iOS::getAdvanceWidth() {
    CTLineRef line = createLine();
    if (!line) return 0.0;
    const double width = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
    CFRelease(line);
    return width;
}

double TextLayout_iOS::getAscent() {
    const std::shared_ptr<Font_iOS> font = std::dynamic_pointer_cast<Font_iOS>(_font);
    return font && font->nativeFont() ? CTFontGetAscent(font->nativeFont()) : 0.0;
}

double TextLayout_iOS::getDescent() {
    const std::shared_ptr<Font_iOS> font = std::dynamic_pointer_cast<Font_iOS>(_font);
    return font && font->nativeFont() ? CTFontGetDescent(font->nativeFont()) : 0.0;
}

} // namespace md
