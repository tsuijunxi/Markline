//
//  TableRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "BlockRenderNode.h"

namespace md {

class TableRenderNode final : public BlockRenderNode {
public:
    explicit TableRenderNode(const RenderNodeMetadata& metadata = {}) : BlockRenderNode(RenderNodeKind::Table, metadata) {}

    std::unique_ptr<RenderNode> cloneForReuse() const override;
    std::unique_ptr<RenderNode> clone() const override;
    void layout(const LayoutContext& context) override;
};

} // namespace md
