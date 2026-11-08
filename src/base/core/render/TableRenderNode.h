#pragma once

#include "BlockRenderNode.h"

namespace md {

class TableRenderNode final : public BlockRenderNode {
public:
    explicit TableRenderNode(const RenderNodeMetadata& metadata = {}) : BlockRenderNode(RenderNodeKind::Table, metadata) {}

    std::unique_ptr<RenderNode> clone() const override;
    void layout(const LayoutContext& context) override;
};

} // namespace md
