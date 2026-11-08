#include "HarfBuzzVendor.h"

namespace md {

HarfBuzzVendorInfo HarfBuzzVendor::info() {
    HarfBuzzVendorInfo info;
    info.targetVersion = "14.2.1";
    info.sourceUrl = "https://github.com/harfbuzz/harfbuzz/releases/tag/14.2.1";
#ifdef MARKLINE_HAS_HARFBUZZ
    info.enabled = true;
#else
    info.enabled = false;
#endif
    return info;
}

}
