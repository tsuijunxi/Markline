#pragma once

#include "RenderNode.h"

namespace md {

class ContainerRenderNode : public RenderNode {
public:
    explicit ContainerRenderNode(RenderNodeKind kind = RenderNodeKind::Generic, const RenderNodeMetadata& metadata = {}) : RenderNode(kind, metadata) {}

    std::unique_ptr<RenderNode> clone() const override;
    void setSourceRange(SourceRange range) { sourceRange_ = range; }
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;
};

} // namespace md
