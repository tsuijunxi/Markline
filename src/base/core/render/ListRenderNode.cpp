//
//  ListRenderNode.cpp
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "ListRenderNode.h"

#include "ListItemRenderNode.h"
#include "RenderNodeLayoutSupport.h"

namespace md {

std::unique_ptr<RenderNode> ListRenderNode::clone() const {
    auto result = std::make_unique<ListRenderNode>();
    result->rightToLeft_ = rightToLeft_;
    cloneInto(*result);
    return result;
}

void ListRenderNode::applyDirectionToItems() {
    for (const auto& child : children_) {
        if (!child || child->kind() != RenderNodeKind::ListItem) continue;
        static_cast<ListItemRenderNode&>(*child).setListRightToLeft(rightToLeft_);
    }
}

IntrinsicSize ListRenderNode::measure(const MeasureContext& context) {
    rightToLeft_ = RenderNodeLayoutSupport::resolvesRightToLeft(*this, context);
    applyDirectionToItems();
    return ContainerRenderNode::measure(context);
}

void ListRenderNode::layout(const LayoutContext& context) {
    applyDirectionToItems();
    ContainerRenderNode::layout(context);
}

} // namespace md
