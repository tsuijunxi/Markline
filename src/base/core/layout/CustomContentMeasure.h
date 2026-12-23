//
//  CustomContentMeasure.h
//  Markline
//
//  Created by tsuijunxi on 12/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "LayoutEnvironment.h"
#include "ResourceSizing.h"
#include <functional>

namespace md {

// Synchronous, deterministic build-thread measurement; identical inputs may be cached.
// No native view or network access. Independent documents may invoke callbacks concurrently.
struct CustomContentMeasureContext {
    LayoutConstraints constraints;
    std::string fontName;
    double fontSize = 14.0;
    int fontStyle = Font::PLAIN;

    bool operator==(const CustomContentMeasureContext& other) const {
        return constraints.minWidth == other.constraints.minWidth && constraints.maxWidth == other.constraints.maxWidth &&
            constraints.minHeight == other.constraints.minHeight && constraints.maxHeight == other.constraints.maxHeight &&
            fontName == other.fontName && fontSize == other.fontSize && fontStyle == other.fontStyle;
    }
};

using CustomContentMeasure = std::function<ResourceSize(const CustomContentMeasureContext&)>;

} // namespace md
