//
//  HarfBuzzVendor.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "HarfBuzzVendor.h"

namespace md {

HarfBuzzVendorInfo HarfBuzzVendor::info() {
    HarfBuzzVendorInfo info;
    info.targetVersion = "14.2.1";
    info.sourceUrl = "https://github.com/harfbuzz/harfbuzz/releases/tag/14.2.1";
    info.enabled = true;
    return info;
}

}
