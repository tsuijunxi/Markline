//
//  ListItemRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ListItemRenderNode.h"

#include "RenderNodeLayoutSupport.h"

#include <algorithm>

namespace md {

std::unique_ptr<RenderNode> ListItemRenderNode::clone() const {
    auto result = std::make_unique<ListItemRenderNode>();
    result->listRightToLeft_ = listRightToLeft_;
    cloneInto(*result);
    return result;
}

IntrinsicSize ListItemRenderNode::measure(const MeasureContext& context) {
    if (children_.empty() || children_.front()->semantic() != RenderSemantic::ListMarker) return ContainerRenderNode::measure(context);
    MeasureContext childContext = resolveEnvironment(context);
    const double leftPadding = std::max(0.0, RenderNodeLayoutSupport::style(childContext).listLeftPadding);
    children_.front()->measure(childContext);
    intrinsicSize_ = children_.front()->intrinsicSize();
    const double markerWidth = intrinsicSize_.maxContentWidth;
    intrinsicSize_.minContentWidth += leftPadding;
    intrinsicSize_.maxContentWidth += leftPadding;
    childContext.constraints.maxWidth = childContext.constraints.maxWidth > 0.0 ? std::max(0.0, childContext.constraints.maxWidth - markerWidth - leftPadding) : 0.0;
    for (size_t index = 1; index < children_.size(); ++index) {
        const IntrinsicSize size = children_[index]->measure(childContext);
        if (index == 1 && children_[index]->kind() != RenderNodeKind::List) {
            intrinsicSize_.minContentWidth += size.minContentWidth;
            intrinsicSize_.maxContentWidth += size.maxContentWidth;
            intrinsicSize_.height = std::max(intrinsicSize_.height, size.height);
            intrinsicSize_.ascent = std::max(intrinsicSize_.ascent, size.ascent);
            intrinsicSize_.descent = std::max(intrinsicSize_.descent, size.descent);
        } else {
            intrinsicSize_.minContentWidth = std::max(intrinsicSize_.minContentWidth, leftPadding + markerWidth + size.minContentWidth);
            intrinsicSize_.maxContentWidth = std::max(intrinsicSize_.maxContentWidth, leftPadding + markerWidth + size.maxContentWidth);
            intrinsicSize_.height += RenderNodeLayoutSupport::headingSpacingBefore(*children_[index], index > 1 ? children_[index - 1].get() : nullptr, childContext) + size.height;
        }
    }
    return intrinsicSize_;
}

void ListItemRenderNode::layout(const LayoutContext& context) {
    if (children_.empty() || children_.front()->semantic() != RenderSemantic::ListMarker) return ContainerRenderNode::layout(context);
    LayoutContext childContext = resolveEnvironment(context);
    const double leftPadding = std::max(0.0, RenderNodeLayoutSupport::style(childContext).listLeftPadding);
    const double width = childContext.constraints.maxWidth > 0.0 ? childContext.constraints.maxWidth : intrinsicSize_.maxContentWidth;
    RenderNode& marker = *children_.front();
    const double markerWidth = marker.intrinsicSize().maxContentWidth;
    const double contentWidth = std::max(0.0, width - markerWidth - leftPadding);
    const double contentX = listRightToLeft_ ? 0.0 : leftPadding + markerWidth;

    childContext.constraints = {markerWidth, markerWidth, 0.0, 0.0};
    marker.layout(childContext);
    FrameRect markerRect = marker.rect();
    markerRect.width = listRightToLeft_ ? RenderNodeLayoutSupport::visibleListMarkerWidth(marker, childContext) : markerWidth;
    markerRect.x = listRightToLeft_ ? std::max(0.0, width - leftPadding - markerRect.width) : leftPadding;
    markerRect.y = 0.0;
    baseline_ = marker.baseline();

    double y = markerRect.height;
    childContext.constraints = {contentWidth, contentWidth, 0.0, 0.0};
    for (size_t index = 1; index < children_.size(); ++index) {
        RenderNode& child = *children_[index];
        child.layout(childContext);
        FrameRect childRect = child.rect();
        childRect.x = contentX;
        childRect.width = contentWidth;
        if (index == 1 && child.kind() != RenderNodeKind::List) {
            baseline_ = std::max(baseline_, child.baseline());
            markerRect.y = std::max(0.0, baseline_ - marker.baseline());
            childRect.y = std::max(0.0, baseline_ - child.baseline());
            y = std::max(markerRect.y + markerRect.height, childRect.y + childRect.height);
        } else {
            y += RenderNodeLayoutSupport::headingSpacingBefore(child, index > 1 ? children_[index - 1].get() : nullptr, childContext);
            childRect.y = y;
            y += childRect.height;
        }
        child.setRect(childRect);
    }
    marker.setRect(markerRect);
    rect_.width = std::max(width, leftPadding + markerWidth + contentWidth);
    rect_.height = y;
}

} // namespace md
