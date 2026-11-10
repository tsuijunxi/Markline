//
//  VerticalMetrics.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  VerticalMetrics.h
//  Markline
//

#ifndef VerticalMetrics_h
#define VerticalMetrics_h

#include "TextShaper.h"

#include <functional>
#include <string>

namespace md {

struct VerticalMetricsRequest {
    TextShaperOptions textOptions;
    double requestedLineHeight = 0.0;
};

using VerticalMetricsProvider = std::function<TextVerticalMetrics(const VerticalMetricsRequest& request)>;

class VerticalMetricsResolver final {
public:
    static TextVerticalMetrics fallback(double lineHeight);
    static TextVerticalMetrics normalize(TextVerticalMetrics metrics, double requestedLineHeight);
    static TextVerticalMetrics resolve(const VerticalMetricsRequest& request, const VerticalMetricsProvider& provider = VerticalMetricsProvider());
    static std::string sourceName(VerticalMetricsSource source);
};

}

#endif
