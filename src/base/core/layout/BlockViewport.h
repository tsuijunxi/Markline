//
//  BlockViewport.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderTypes.h"

namespace md {
enum class BlockOverflowMode { Visible, Clip, Scroll };
struct BlockViewportOffset { double x = 0.0; double y = 0.0; };
struct BlockViewport {
    FrameRect viewportRect = {0, 0, 0, 0};
    FrameRect contentRect = {0, 0, 0, 0};
    BlockViewportOffset offset;
    BlockViewportOffset maxOffset;
    BlockOverflowMode overflowX = BlockOverflowMode::Clip;
    BlockOverflowMode overflowY = BlockOverflowMode::Clip;
    bool horizontalOverflow = false;
    bool verticalOverflow = false;
    bool horizontallyScrollable() const;
    bool verticallyScrollable() const;
    FrameRect visibleContentRect() const;
    FrameRect contentRectInViewport(FrameRect contentRect) const;
    BlockViewportOffset contentOffsetForViewportPoint(double x, double y) const;
    void setOffset(double x, double y);
    static BlockViewport build(double contentWidth, double contentHeight, double viewportWidth, double viewportHeight,
        BlockOverflowMode overflowX = BlockOverflowMode::Clip, BlockOverflowMode overflowY = BlockOverflowMode::Clip,
        double scrollX = 0.0, double scrollY = 0.0);

private:
    static double normalizedExtent(double value);
    static double maximumOffset(double content, double viewport, BlockOverflowMode mode);
    static double clampedOffset(double value, double maximum);
    static FrameRect intersection(FrameRect left, FrameRect right);
};
}
