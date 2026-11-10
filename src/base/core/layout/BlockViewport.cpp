//
//  BlockViewport.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "BlockViewport.h"

#include <algorithm>
#include <cmath>

namespace md {

double BlockViewport::normalizedExtent(double value) {
    return std::isfinite(value) && value > 0.0 ? value : 0.0;
}

double BlockViewport::maximumOffset(double content, double viewport, BlockOverflowMode mode) {
    return mode == BlockOverflowMode::Scroll ? std::max(0.0, content - viewport) : 0.0;
}

double BlockViewport::clampedOffset(double value, double maximum) {
    return std::isfinite(value) ? std::max(0.0, std::min(value, maximum)) : 0.0;
}

FrameRect BlockViewport::intersection(FrameRect left, FrameRect right) {
    const double x = std::max(left.x, right.x);
    const double y = std::max(left.y, right.y);
    const double maxX = std::min(left.x + left.width, right.x + right.width);
    const double maxY = std::min(left.y + left.height, right.y + right.height);
    return {x, y, std::max(0.0, maxX - x), std::max(0.0, maxY - y)};
}

bool BlockViewport::horizontallyScrollable() const {
    return overflowX == BlockOverflowMode::Scroll && horizontalOverflow && maxOffset.x > 0.0;
}

bool BlockViewport::verticallyScrollable() const {
    return overflowY == BlockOverflowMode::Scroll && verticalOverflow && maxOffset.y > 0.0;
}

FrameRect BlockViewport::visibleContentRect() const {
    return {offset.x, offset.y, viewportRect.width, viewportRect.height};
}

FrameRect BlockViewport::contentRectInViewport(FrameRect rect) const {
    rect.x -= offset.x;
    rect.y -= offset.y;
    return intersection(rect, viewportRect);
}

BlockViewportOffset BlockViewport::contentOffsetForViewportPoint(double x, double y) const {
    return {x - viewportRect.x + offset.x, y - viewportRect.y + offset.y};
}

void BlockViewport::setOffset(double x, double y) {
    offset.x = clampedOffset(x, maxOffset.x);
    offset.y = clampedOffset(y, maxOffset.y);
}

BlockViewport BlockViewport::build(double contentWidth, double contentHeight, double viewportWidth, double viewportHeight, BlockOverflowMode overflowX,
    BlockOverflowMode overflowY, double scrollX, double scrollY) {
    BlockViewport result;
    result.contentRect = {0.0, 0.0, normalizedExtent(contentWidth), normalizedExtent(contentHeight)};
    result.viewportRect = {0.0, 0.0, normalizedExtent(viewportWidth), normalizedExtent(viewportHeight)};
    result.overflowX = overflowX;
    result.overflowY = overflowY;
    result.horizontalOverflow = result.contentRect.width > result.viewportRect.width;
    result.verticalOverflow = result.contentRect.height > result.viewportRect.height;
    result.maxOffset = {maximumOffset(result.contentRect.width, result.viewportRect.width, overflowX),
        maximumOffset(result.contentRect.height, result.viewportRect.height, overflowY)};
    result.setOffset(scrollX, scrollY);
    return result;
}

} // namespace md
