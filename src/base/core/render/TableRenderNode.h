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
    // Called only after matching every cell of the preceding table.
    void retainColumnWidths(const TableRenderNode& previous, size_t rows);

private:
    std::vector<double> naturalWidths_;
    size_t retainedRows_ = 0;
};

} // namespace md
