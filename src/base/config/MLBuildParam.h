//
//  MLBuildParam.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "Constants.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace md {

struct MLBuildParam {
    int type = 0;
    int style = 0;
    double maxWidth = 1.0;
    double fontSize = 14.0;
    double screenScale = 1.0;
    double lineHeightMultiple = 0.35;
    Align align = Align::Natural;
    std::string fontName;
    bool enableRTL = false;
    // Opt-in syntax; otherwise backslash punctuation keeps Markdown semantics.
    bool enableMath = false;

    void normalize() {
        const auto normalized = [](double value, double fallback, double minimum, double maximum) {
            return std::isfinite(value) ? std::max(minimum, std::min(value, maximum)) : fallback;
        };
        maxWidth = normalized(maxWidth, 1.0, 1.0, 32768.0);
        fontSize = normalized(fontSize, 14.0, 1.0, 512.0);
        screenScale = normalized(screenScale, 1.0, 0.1, 16.0);
        lineHeightMultiple = normalized(lineHeightMultiple, 0.35, 0.0, 10.0);
        if (align < Align::Natural || align > Align::Justified) align = Align::Natural;
    }
};

} // namespace md
