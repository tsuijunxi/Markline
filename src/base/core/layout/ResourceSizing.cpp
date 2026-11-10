//
//  ResourceSizing.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ResourceSizing.h"

#include <algorithm>
#include <cmath>

namespace md {

namespace {

double normalizedExtent(double value, double maximumExtent) {
    if (!std::isfinite(value) || value <= 0.0) return 0.0;
    return std::min(value, maximumExtent);
}

}

bool ResourceSize::isValid() const {
    return std::isfinite(width) && std::isfinite(height) && std::isfinite(depth) && width >= 0.0 && height >= 0.0 && depth >= 0.0;
}

ResourceSize ResourceSize::normalized(double maximumExtent) const {
    const double limit = std::isfinite(maximumExtent) && maximumExtent > 0.0 ? maximumExtent : 32768.0;
    return {normalizedExtent(width, limit), normalizedExtent(height, limit), normalizedExtent(depth, limit)};
}

}
