#include "FriBidiVendor.h"

namespace md {

FriBidiVendorInfo FriBidiVendor::info() {
    FriBidiVendorInfo info;
    info.targetVersion = "1.0.16";
    info.sourceUrl = "https://github.com/fribidi/fribidi/releases/tag/v1.0.16";
    info.license = "LGPL-2.1-or-later";
#ifdef MARKLINE_HAS_FRIBIDI
    info.enabled = true;
#else
    info.enabled = false;
#endif
    return info;
}

}
