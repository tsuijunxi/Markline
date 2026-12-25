//
//  ValueBridge.h
//  Markline
//
//  Created by tsuijunxi on 10/5/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#import <UIKit/UIKit.h>
#include <map>
#include <string>
#include "Color_iOS.h"


namespace md {

class ValueBridge final {
public:
    static NSDictionary* dictionary(const std::map<std::string, std::string>& attributes);
    static NSString* string(const std::string& value);
    static std::string utf8(NSString* value);
    static std::shared_ptr<Color_iOS> color(UIColor* value);
    static UIColor* color(const std::shared_ptr<Color>& value);
};

} // namespace md
