//
//  MLValueBridge.mm
//  Markline
//
//  Created by tsuijunxi on 10/5/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "MLValueBridge.h"
#include "Color_iOS.h"
#include <string>
#include <map>

namespace md {

NSDictionary* MLValueBridge::dictionary(const std::map<std::string, std::string>& attributes) {
    NSMutableDictionary<NSString*, NSString*> *dic = [NSMutableDictionary new];
    for(auto& iter : attributes) {
        NSString *key = [NSString stringWithUTF8String:iter.first.c_str()];
        NSString *value = [NSString stringWithUTF8String:iter.second.c_str()];
        [dic setValue:value forKey:key];
    }
    return dic;
}


NSString* MLValueBridge::string(const std::string& value) {
    NSString* result = [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding];
    return result ?: @"";
}

std::shared_ptr<Color_iOS> MLValueBridge::color(UIColor* value) {
    if (!value) return nullptr;
    CGFloat red = 0.0;
    CGFloat green = 0.0;
    CGFloat blue = 0.0;
    CGFloat alpha = 0.0;
    if (![value getRed:&red green:&green blue:&blue alpha:&alpha]) {
        CGFloat white = 0.0;
        if (![value getWhite:&white alpha:&alpha]) return nullptr;
        red = green = blue = white;
    }
    return std::make_shared<Color_iOS>(red, green, blue, alpha);
}

UIColor* MLValueBridge::color(const std::shared_ptr<Color>& value) {
    if (!value) return nullptr;
    std::shared_ptr<Color_iOS> iosColor = std::static_pointer_cast<Color_iOS>(value);
    return [UIColor colorWithCGColor:iosColor->_color];
}

} // namespace md
