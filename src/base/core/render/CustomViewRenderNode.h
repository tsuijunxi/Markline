//
//  CustomViewRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "LeafRenderNode.h"
#include "ResourceSizing.h"

namespace md {

class CustomViewRenderNode final : public LeafRenderNode {
public:
    explicit CustomViewRenderNode(std::shared_ptr<View> view, const RenderNodeMetadata& metadata = {}) : LeafRenderNode(intrinsicSizeFor(view), RenderNodeKind::CustomView, metadata) {
        setPlatformView(std::move(view));
    }

    std::unique_ptr<RenderNode> clone() const override {
        auto result = std::make_unique<CustomViewRenderNode>(platformView_);
        cloneInto(*result);
        return result;
    }

    bool supportsStructuralReuse() const override { return false; }

private:
    static IntrinsicSize intrinsicSizeFor(const std::shared_ptr<View>& view) {
        if (!view) return {};
        const ResourceSize size = ResourceSize{view->getWidth(), view->getHeight(), view->getDepth()}.normalized();
        return {size.width, size.width, size.height + size.depth, size.height, size.depth};
    }
};

} // namespace md
