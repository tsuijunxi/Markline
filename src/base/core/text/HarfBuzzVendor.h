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
