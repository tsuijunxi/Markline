//
//  FriBidiVendor.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <string>

namespace md {

struct FriBidiVendorInfo {
    std::string targetVersion;
    std::string sourceUrl;
    std::string license;
    bool enabled = false;
};

class FriBidiVendor final {
public:
    static FriBidiVendorInfo info();
};

}
