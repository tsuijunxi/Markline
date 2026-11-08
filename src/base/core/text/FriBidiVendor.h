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
