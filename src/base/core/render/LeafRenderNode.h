#pragma once

#include "RenderNode.h"

namespace md {

class LeafRenderNode : public RenderNode {
public:
    explicit LeafRenderNode(IntrinsicSize intrinsic = {}, RenderNodeKind kind = RenderNodeKind::Leaf, const RenderNodeMetadata& metadata = {});

    std::unique_ptr<RenderNode> clone() const override;
    void setSourceRange(SourceRange range) { sourceRange_ = range; }
    IntrinsicSize measure(const MeasureContext& context) override;
    void layout(const LayoutContext& context) override;
};

} // namespace md
