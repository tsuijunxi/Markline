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
