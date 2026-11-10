//
//  ListItemRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "BlockRenderNode.h"

namespace md {

class ListItemRenderNode final : public BlockRenderNode {
public:
    explicit ListItemRenderNode(const RenderNodeMetadata& metadata = {}) : BlockRenderNode(RenderNodeKind::ListItem, metadata) {}

    void setListRightToLeft(bool rightToLeft) { listRightToLeft_ = rightToLeft; }
    bool isListRightToLeft() const { return listRightToLeft_; }
    std::unique_ptr<RenderNode> clone() const override;
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;

private:
    bool listRightToLeft_ = false;
};

} // namespace md
