//
//  QuoteRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "BlockRenderNode.h"

namespace md {

class QuoteRenderNode final : public BlockRenderNode {
public:
    explicit QuoteRenderNode(const RenderNodeMetadata& metadata = {}) : BlockRenderNode(RenderNodeKind::Quote, metadata) {}

    bool isRightToLeft() const { return rightToLeft_; }
    std::unique_ptr<RenderNode> clone() const override;
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;

private:
    bool rightToLeft_ = false;
};

} // namespace md
