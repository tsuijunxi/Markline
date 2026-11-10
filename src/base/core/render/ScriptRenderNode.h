//
//  ScriptRenderNode.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include "RenderNode.h"

namespace md {

class ScriptRenderNode final : public RenderNode {
public:
    ScriptRenderNode(std::unique_ptr<RenderNode> base, std::unique_ptr<RenderNode> subscript, std::unique_ptr<RenderNode> superscript, const RenderNodeMetadata& metadata = {});

    std::unique_ptr<RenderNode> clone() const override;
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;

private:
    size_t subscriptIndex_ = static_cast<size_t>(-1);
    size_t superscriptIndex_ = static_cast<size_t>(-1);
};

} // namespace md
