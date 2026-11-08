#pragma once

#include "ContainerRenderNode.h"

namespace md {

class InlineRenderNode : public ContainerRenderNode {
public:
    explicit InlineRenderNode(const RenderNodeMetadata& metadata = {}) : ContainerRenderNode(RenderNodeKind::Inline, metadata) {}

    std::unique_ptr<RenderNode> clone() const override;
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;
};

} // namespace md
