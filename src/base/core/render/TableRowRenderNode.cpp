//
//  TableRowRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "TableRowRenderNode.h"

#include <algorithm>

namespace md {

std::unique_ptr<RenderNode> TableRowRenderNode::clone() const {
    auto result = std::make_unique<TableRowRenderNode>();
    cloneInto(*result);
    return result;
}

IntrinsicSize TableRowRenderNode::measure(const MeasureContext& context) {
    const MeasureContext childContext = resolveEnvironment(context);
    intrinsicSize_ = {};
    for (const auto& child : children_) {
        const IntrinsicSize size = child->reusesCommittedLayout() ? child->intrinsicSize() : child->measure(childContext);
        intrinsicSize_.minContentWidth += size.minContentWidth;
        intrinsicSize_.maxContentWidth += size.maxContentWidth;
        intrinsicSize_.height = std::max(intrinsicSize_.height, size.height);
        intrinsicSize_.ascent = std::max(intrinsicSize_.ascent, size.ascent);
        intrinsicSize_.descent = std::max(intrinsicSize_.descent, size.descent);
    }
    return intrinsicSize_;
}

void TableRowRenderNode::layout(const LayoutContext& context) {
    LayoutContext childContext = resolveEnvironment(context);
    const double width = std::max(intrinsicSize_.maxContentWidth, context.constraints.minWidth);
    double x = 0.0;
    double height = 0.0;
    for (const auto& child : children_) {
        const double childWidth = child->intrinsicSize().maxContentWidth;
        childContext.constraints = {childWidth, childWidth, 0.0, 0.0};
        child->layout(childContext);
        FrameRect childRect = child->rect();
        childRect.x = x;
        childRect.y = 0.0;
        childRect.width = childWidth;
        child->setRect(childRect);
        x += childWidth;
        height = std::max(height, childRect.height);
    }
    rect_.width = std::max(width, x);
    rect_.height = height;
}

} // namespace md
