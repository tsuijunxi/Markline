//
//  ResourceSizing.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "InteractionTypes.h"

#include <string>

namespace md {

enum class ResourceSizingKind {
    Image = 0,
    CustomView
};

struct ResourceSize {
    double width = 0.0;
    double height = 0.0;
    double depth = 0.0;

    bool isValid() const;
    ResourceSize normalized(double maximumExtent = 32768.0) const;
};

struct ResourceSizingRequest {
    std::string resourceId;
    ResourceSizingKind kind = ResourceSizingKind::Image;
    ResourceSize placeholderSize;
    SourceRange sourceRange;
    std::string url;
};

}
