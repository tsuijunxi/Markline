//
//  TableRowRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "BlockRenderNode.h"

namespace md {

class TableRowRenderNode final : public BlockRenderNode {
public:
    explicit TableRowRenderNode(const RenderNodeMetadata& metadata = {}) : BlockRenderNode(RenderNodeKind::TableRow, metadata) {}

    std::unique_ptr<RenderNode> clone() const override;
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;
};

} // namespace md
