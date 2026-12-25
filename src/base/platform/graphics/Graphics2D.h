//
//  Graphics2D.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "GraphicsPaint.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>


namespace md { class Color; }
namespace md { class Font; }
namespace md { class View; }
namespace md { class CustomElementRasterImage; }
namespace md { struct FrameRect; struct GlyphRunPaintRequest; struct RenderPlan; }

namespace md {

struct TextSpan {
    std::size_t startUtf16 = 0;
    std::size_t endUtf16 = 0;
    uint32_t foregroundRGBA = 0;
    bool hasForegroundColor = false;
};

struct GraphicsTextPaint {
    std::string text;
    std::vector<TextSpan> spans;
    double x = 0.0;
    double baseline = 0.0;
    bool clipped = false;
    double clipX = 0.0;
    double clipY = 0.0;
    double clipWidth = 0.0;
    double clipHeight = 0.0;
};

class Graphics2D {
    
public:
    virtual ~Graphics2D() = default;

    // Platforms retain the plan during canvas transactions; command interpretation stays in the shared C++ painter.
    virtual RenderPlanPaintResult paint(const std::shared_ptr<const RenderPlan>& plan, double originX = 0.0, double originY = 0.0, const FrameRect* clip = nullptr, PaintMode mode = PaintMode::Draw) = 0;
    
    virtual bool clipBounds(FrameRect& bounds) const = 0;
    
    virtual void setColor(const std::shared_ptr<Color>& color) = 0;
    
    virtual std::shared_ptr<Color> getColor() = 0;
    
    virtual std::shared_ptr<Font> getFont() = 0;
    
    virtual void setFont(const std::shared_ptr<Font>& font) = 0;
    
    virtual void fillRect(double x, double y, double width, double height) = 0;

    virtual void fillRoundedRect(double x, double y, double width, double height, double radiusX, double radiusY) = 0;

    virtual bool draw(const GraphicsTextPaint& text) = 0;

    virtual GlyphPaintResult drawGlyphRun(const GlyphRunPaintRequest& request, PaintMode mode = PaintMode::Draw) = 0;
    
    virtual bool draw(const std::shared_ptr<View>& view) = 0;

    /// Consumes an already prepared raster product; it must not decode on paint.
    virtual bool drawRasterImage(const std::shared_ptr<const CustomElementRasterImage>&, double, double, double, double) { return false; }

};
}
