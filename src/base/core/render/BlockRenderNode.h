//
//  BlockRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "ContainerRenderNode.h"

namespace md {

class BlockRenderNode : public ContainerRenderNode {
public:
    explicit BlockRenderNode(RenderNodeKind kind = RenderNodeKind::Generic, const RenderNodeMetadata& metadata = {}) : ContainerRenderNode(kind, metadata) {}

    std::unique_ptr<RenderNode> clone() const override {
        auto result = std::make_unique<BlockRenderNode>(kind_);
        cloneInto(*result);
        return result;
    }
};

} // namespace md
