//
//  ContainerRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ContainerRenderNode.h"
#include "RenderNodeLayoutSupport.h"

#include <algorithm>

namespace md {

std::unique_ptr<RenderNode> ContainerRenderNode::clone() const {
    auto result = std::make_unique<ContainerRenderNode>(kind_);
    cloneInto(*result);
    return result;
}

IntrinsicSize ContainerRenderNode::measure(const MeasureContext& context) {
    const MeasureContext childContext = resolveEnvironment(context);
    intrinsicSize_ = {};
    bool firstChild = true;
    const RenderNode* previous = nullptr;
    for (const auto& child : children_) {
        const IntrinsicSize size = child->reusesCommittedLayout() ? child->intrinsicSize() : child->measure(childContext);
        intrinsicSize_.minContentWidth = std::max(intrinsicSize_.minContentWidth, size.minContentWidth);
        intrinsicSize_.maxContentWidth = std::max(intrinsicSize_.maxContentWidth, size.maxContentWidth);
        intrinsicSize_.height += RenderNodeLayoutSupport::headingSpacingBefore(*child, previous, childContext) + size.height;
        if (firstChild) {
            intrinsicSize_.ascent = size.ascent;
            firstChild = false;
        }
        previous = child.get();
    }
    intrinsicSize_.descent = std::max(0.0, intrinsicSize_.height - intrinsicSize_.ascent);
    return intrinsicSize_;
}

void ContainerRenderNode::layout(const LayoutContext& context) {
    LayoutContext childContext = resolveEnvironment(context);
    const double width = childContext.constraints.maxWidth > 0.0 ? childContext.constraints.maxWidth : intrinsicSize_.maxContentWidth;
    double y = 0.0;
    baseline_ = 0.0;
    const RenderNode* previous = nullptr;
    for (const auto& child : children_) {
        y += RenderNodeLayoutSupport::headingSpacingBefore(*child, previous, childContext);
        childContext.constraints = {0.0, width, 0.0, 0.0};
        if (!child->reusesCommittedLayout()) child->layout(childContext);
        FrameRect childRect = child->rect();
        childRect.x = 0.0;
        childRect.y = y;
        child->setRect(childRect);
        if (baseline_ <= 0.0) baseline_ = childRect.y + child->baseline();
        y += childRect.height;
        previous = child.get();
    }
    rect_.width = width;
    rect_.height = y;
}

} // namespace md
