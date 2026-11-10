//
//  HarfBuzzVendor.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <string>

namespace md {

struct HarfBuzzVendorInfo {
    std::string targetVersion;
    std::string sourceUrl;
    bool enabled = false;
};

class HarfBuzzVendor final {
public:
    static HarfBuzzVendorInfo info();
};

}
