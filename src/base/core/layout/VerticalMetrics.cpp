//
//  VerticalMetrics.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

//
//  VerticalMetrics.cpp
//  Markline
//

#include "VerticalMetrics.h"

#include <algorithm>
#include <cmath>

namespace md {

bool TextVerticalMetrics::isValid() const {
    return std::isfinite(ascent) && std::isfinite(descent) && std::isfinite(leading) && std::isfinite(lineGap) && std::isfinite(lineHeight) && std::isfinite(baseline) &&
        ascent >= 0.0 && descent >= 0.0 && leading >= 0.0 && lineHeight > 0.0 && baseline >= 0.0 && baseline <= lineHeight;
}

TextVerticalMetrics VerticalMetricsResolver::fallback(double lineHeight) {
    if (!std::isfinite(lineHeight) || lineHeight <= 0.0) lineHeight = 1.0;

    TextVerticalMetrics metrics;
    metrics.lineHeight = lineHeight;
    metrics.baseline = lineHeight * 0.8;
    metrics.ascent = metrics.baseline;
    metrics.descent = lineHeight - metrics.baseline;
    metrics.leading = 0.0;
    metrics.lineGap = 0.0;
    metrics.source = VerticalMetricsSource::Fallback;
    return metrics;
}

TextVerticalMetrics VerticalMetricsResolver::normalize(TextVerticalMetrics metrics, double requestedLineHeight) {
    if (!std::isfinite(metrics.ascent) || !std::isfinite(metrics.descent) || !std::isfinite(metrics.leading) ||
        !std::isfinite(metrics.lineGap) || metrics.ascent + metrics.descent <= 0.0) return fallback(requestedLineHeight);
    metrics.ascent = std::max(0.0, metrics.ascent);
    metrics.descent = std::max(0.0, metrics.descent);
    metrics.lineGap = std::max(0.0, metrics.lineGap);
    const double naturalLeading = std::max({0.0, metrics.leading, metrics.lineGap});
    const double naturalHeight = std::max(metrics.ascent + metrics.descent + naturalLeading, std::isfinite(metrics.lineHeight) ? metrics.lineHeight : 0.0);
    metrics.lineHeight = std::max(naturalHeight, std::isfinite(requestedLineHeight) ? requestedLineHeight : 0.0);
    metrics.leading = metrics.lineHeight - metrics.ascent - metrics.descent;
    metrics.baseline = metrics.ascent + metrics.leading * 0.5;
    return metrics;
}

TextVerticalMetrics VerticalMetricsResolver::resolve(const VerticalMetricsRequest& request, const VerticalMetricsProvider& provider) {
    if (provider) {
        TextVerticalMetrics metrics = normalize(provider(request), request.requestedLineHeight);
        if (metrics.isValid()) return metrics;
    }
    return fallback(request.requestedLineHeight);
}

std::string VerticalMetricsResolver::sourceName(VerticalMetricsSource source) {
    switch (source) {
        case VerticalMetricsSource::Fallback: return "fallback";
        case VerticalMetricsSource::PlatformFont: return "platformFont";
        case VerticalMetricsSource::HarfBuzzFont: return "harfbuzzFont";
        case VerticalMetricsSource::Custom: return "custom";
    }
    return "unknown";
}

}
