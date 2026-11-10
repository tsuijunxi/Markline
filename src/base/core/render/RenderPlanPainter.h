//
//  RenderPlanPainter.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderPlan.h"
#include "Graphics2D.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace md {

class Color;
class Graphics2D;

struct RenderPlanTextPaint {
    std::string text;
    std::vector<TextSpan> spans;
    FrameRect rect;
    FrameRect visibleRect;
    double baseline = 0.0;
    std::string fontName;
    int fontSize = 14;
    int fontStyle = 0;
    bool clipped = false;
    double leadingPadding = 0.0;
};

class RenderPlanPainter final {
public:
    RenderPlanPainter(const RenderPlan& plan, Graphics2D& graphics, double originX = 0.0, double originY = 0.0, const FrameRect* clip = nullptr, PaintMode mode = PaintMode::Draw);

    RenderPlanPaintResult paint();

private:
    std::shared_ptr<Color> colorForRGBA(uint32_t rgba) const;
    std::shared_ptr<Color> foregroundColorFor(const FrameRenderPayload& payload) const;
    std::shared_ptr<Color> backgroundColorFor(const FrameRenderPayload& payload) const;
    static bool isCodeText(const FrameRenderPayload& payload);

    RenderPlanTextPaint resolveTextPaint(const FrameRenderCommand& command) const;
    GlyphRunPaintRequest resolveGlyphPaint(const FrameRenderPayload& payload) const;
    void fillRect(const FrameRect& rect);
    void fillInlineCodeBackground(const FrameRect& rect);
    bool paintText(const FrameRenderCommand& command);
    void paintRule(const FrameRenderCommand& command);
    void paintContainer(const FrameRenderCommand& command);
    bool paintTableCell(const FrameRenderCommand& command);
    void paintCommand(const FrameRenderCommand& command);

    const RenderPlan& plan_;
    Graphics2D* graphics_;
    double originX_ = 0.0;
    double originY_ = 0.0;
    FrameRect clip_;
    bool hasClip_ = false;
    PaintMode mode_ = PaintMode::Draw;
    RenderPlanPaintResult result_;
};

} // namespace md
