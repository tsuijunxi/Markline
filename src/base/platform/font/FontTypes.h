//
//  FontTypes.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <cstdint>
#include <string>

namespace md {

enum class VerticalMetricsSource {
    Fallback,
    PlatformFont,
    HarfBuzzFont,
    Custom
};

struct TextVerticalMetrics {
    double ascent = 0.0;
    double descent = 0.0;
    double leading = 0.0;
    double lineGap = 0.0;
    double baseline = 0.0;
    double lineHeight = 0.0;
    VerticalMetricsSource source = VerticalMetricsSource::Fallback;

    bool isValid() const;
};

enum class TextDirection { LeftToRight, RightToLeft, Neutral };

struct OpenTypeFeature {
    std::string tag;
    bool enabled = true;
    unsigned int start = 0;
    unsigned int end = 0xFFFFFFFFu;
};

struct FontVariationAxis {
    std::string tag;
    double value = 0.0;
};

struct GlyphRecord {
    uint32_t glyphId = 0;
    uint32_t cluster = 0;
    double xAdvance = 0.0;
    double yAdvance = 0.0;
    double xOffset = 0.0;
    double yOffset = 0.0;
};

enum class GlyphOutlineFormat { TrueTypeGlyf, Cff, Cff2, ColorLayers, BitmapColor, SvgColor, Unknown };
enum class GlyphOutlineVerb { MoveTo, LineTo, QuadTo, CubicTo, Close };

struct GlyphOutlineCommand {
    GlyphOutlineVerb verb = GlyphOutlineVerb::MoveTo;
    double x1 = 0.0;
    double y1 = 0.0;
    double x2 = 0.0;
    double y2 = 0.0;
    double x3 = 0.0;
    double y3 = 0.0;
};

} // namespace md
