//
//  TableCellRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "BlockRenderNode.h"

namespace md {

class TableCellRenderNode final : public BlockRenderNode {
public:
    explicit TableCellRenderNode(Align alignment = Align::Left, const RenderNodeMetadata& metadata = {}) : BlockRenderNode(RenderNodeKind::TableCell, metadata), alignment_(alignment) {}

    // The cell carries the unconstrained first pass. Its paragraph holds
    // the second pass at the resolved column width.
    void retainIntrinsicSize(const TableCellRenderNode& previous) {
        intrinsicSize_ = previous.intrinsicSize_;
        resolvedEnvironment_ = previous.resolvedEnvironment_;
        hasResolvedEnvironment_ = previous.hasResolvedEnvironment_;
        setReusesCommittedLayout(true);
    }

    Align alignment() const { return alignment_; }
    std::unique_ptr<RenderNode> clone() const override {
        auto result = std::make_unique<TableCellRenderNode>(alignment_);
        cloneInto(*result);
        return result;
    }

private:
    Align alignment_;
};

} // namespace md
