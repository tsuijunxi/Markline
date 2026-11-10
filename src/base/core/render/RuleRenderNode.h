//
//  RuleRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderNode.h"

namespace md {

class RuleRenderNode final : public RenderNode {
public:
    explicit RuleRenderNode(double thickness = 1.0, double verticalMargin = 8.0, const RenderNodeMetadata& metadata = {});

    std::unique_ptr<RenderNode> clone() const override;
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;

private:
    double thickness_;
    double verticalMargin_;
};

} // namespace md
