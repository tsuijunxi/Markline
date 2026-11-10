//
//  TableSectionRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "BlockRenderNode.h"

namespace md {

class TableSectionRenderNode final : public BlockRenderNode {
public:
    explicit TableSectionRenderNode(RenderNodeKind kind, const RenderNodeMetadata& metadata = {}) : BlockRenderNode(kind, metadata) {}

    std::unique_ptr<RenderNode> clone() const override {
        auto result = std::make_unique<TableSectionRenderNode>(kind_);
        cloneInto(*result);
        return result;
    }
};

} // namespace md
